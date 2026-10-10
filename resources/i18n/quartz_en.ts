<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en" sourcelanguage="zh_CN">
    <context>
        <name>AlignCalib</name>
        <message>
            <source>%1 应为 %2 个点，当前 %3 个</source>
            <translation>%1 should be an array of %2 points, got %3</translation>
        </message>
        <message>
            <source>AlignCalibRecord::fromJson：输出指针为空</source>
            <translation>AlignCalibRecord::fromJson: output pointer is null</translation>
        </message>
        <message>
            <source>%1 最多 %2 组，当前 %3 组</source>
            <translation>%1 allows at most %2 groups, got %3</translation>
        </message>
        <message>
            <source>标定参数有 %1 组，工位位置数是 %2（位置数改过的话要重新标定）</source>
            <translation>Calibration has %1 parameter groups but the station has %2 positions (recalibrate after changing the position count)</translation>
        </message>
        <message>
            <source>标定结果有 %1 组，应为 %2 组（位置数 %3 ×（1 + 扩展数 %4））</source>
            <translation>Calibration has %1 result groups, expected %2 (%3 positions x (1 + %4 extensions))</translation>
        </message>
    </context>
    <context>
        <name>AlignConfig</name>
        <message>
            <source>%1 只认 +1 / -1（平台轴不能是「不动」），当前 %2</source>
            <translation>%1 only accepts +1 / -1 (a stage axis cannot be "fixed"), got %2</translation>
        </message>
        <message>
            <source>%1 缺 index（位置号）</source>
            <translation>%1 is missing index (position number)</translation>
        </message>
        <message>
            <source>%1 配了定位节点但缺 station（Quartz 工位名）</source>
            <translation>%1 sets a locating node but is missing station (Quartz station name)</translation>
        </message>
        <message>
            <source>%1（%2）必须大于 %3（%4）</source>
            <translation>%1 (%2) must be greater than %3 (%4)</translation>
        </message>
        <message>
            <source>%1：位置数 %2 不能少于相机数 %3</source>
            <translation>%1: position count %2 cannot be less than camera count %3</translation>
        </message>
        <message>
            <source>%1：目标 / 对象分离时相机数至少 2，当前 %2</source>
            <translation>%1: target/object separation needs at least 2 cameras, got %2</translation>
        </message>
        <message>
            <source>%1：目标 / 对象分离时位置数只能是 4、6、…、16，当前 %2</source>
            <translation>%1: with target/object separation the position count must be 4, 6, ..., 16, got %2</translation>
        </message>
        <message>
            <source>%1：目标 / 对象不分离时位置数不能超过 8，当前 %2</source>
            <translation>%1: without target/object separation the position count cannot exceed 8, got %2</translation>
        </message>
        <message>
            <source>%1.name 不能为空、不能含 \ / : * ? " &lt; &gt; | 与首尾空白、不能以「.」开头或结尾、不能以 .old / .staging 结尾、不能是 CON / NUL / COM1 这类设备名（它是运行数据目录名），当前「%2」</source>
            <translation>%1.name must not be empty, contain \ / : * ? " &lt; &gt; | or leading/trailing spaces, start or end with ".", end with .old / .staging, or be a device name such as CON / NUL / COM1 (it is the runtime data directory name); current "%2"</translation>
        </message>
        <message>
            <source>%1：位置号 %2 重复</source>
            <translation>%1: position number %2 is duplicated</translation>
        </message>
        <message>
            <source>目标</source>
            <translation>target</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>虚拟对象</source>
            <translation>virtual object</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>calibration</translation>
        </message>
        <message>
            <source>对位工位 %1：平台类型 %2 不在 P1 范围（只支持 0 = XYD）</source>
            <translation>Alignment station %1: stage type %2 is outside P1 scope (only 0 = XYD is supported)</translation>
        </message>
        <message>
            <source>对位工位 %1：中间平台类型 %2 不在 P1 范围（只支持 0 = XYD）</source>
            <translation>Alignment station %1: intermediate stage type %2 is outside P1 scope (only 0 = XYD is supported)</translation>
        </message>
        <message>
            <source>对位工位 %1：相机安装方式 %2 不在 P1 范围（只支持 0 = 独立固定）</source>
            <translation>Alignment station %1: camera mounting %2 is outside P1 scope (only 0 = separate fixed is supported)</translation>
        </message>
        <message>
            <source>对位工位 %1：位置数 %2（%3）没有对应的对位方式（只有每侧 1..5 个点的 1v1…5v5）</source>
            <translation>Alignment workstation %1: position count %2 (%3) has no matching alignment method (only 1v1...5v5 with 1..5 points per side)</translation>
        </message>
        <message>
            <source>目标对象分离</source>
            <translation>target/object separated</translation>
        </message>
        <message>
            <source>不分离</source>
            <translation>not separated</translation>
        </message>
        <message>
            <source>对位工位 %1：PLC 协议号 %2 不在 P1 范围（只支持 62 / 65 / 34 / 36 / 64）</source>
            <translation>Alignment station %1: PLC protocol %2 is outside P1 scope (only 62 / 65 / 34 / 36 / 64 are supported)</translation>
        </message>
        <message>
            <source>AlignConfig::fromJson：输出指针为空</source>
            <translation>AlignConfig::fromJson: output pointer is null</translation>
        </message>
        <message>
            <source>align 段的格式版本 %1 比本程序认得的 %2 新，请用更新版本的程序打开</source>
            <translation>The align section format version %1 is newer than this program's %2; open it with a newer version</translation>
        </message>
        <message>
            <source>align.workstations 最多 %1 个工位，当前 %2</source>
            <translation>align.workstations allows at most %1 stations, got %2</translation>
        </message>
        <message>
            <source>align.workstations 里工位名重复（不分大小写）：%1</source>
            <translation>Duplicate station name in align.workstations (case-insensitive): %1</translation>
        </message>
        <message>
            <source>align.workstations 里 bvIndex 重复：%1（工位 %2）</source>
            <translation>Duplicate bvIndex in align.workstations: %1 (station %2)</translation>
        </message>
        <message>
            <source>对位工位 %1 没有配 PLC 通道（comm.channel）</source>
            <translation>Alignment station %1 has no PLC channel (comm.channel)</translation>
        </message>
        <message>
            <source>对位工位 %1 引用的 PLC 通道「%2」在方案的 comm 段里不存在</source>
            <translation>PLC channel "%2" referenced by alignment station %1 does not exist in the recipe's comm section</translation>
        </message>
        <message>
            <source>对位工位 %1 位置 %2 的%3节点「%4」所在的工位「%5」在方案里不存在</source>
            <translation>Alignment station %1 position %2: the station "%5" of the %3 node "%4" does not exist in the recipe</translation>
        </message>
        <message>
            <source>对位工位 %1 位置 %2 的%3节点「%4」在工位「%5」里不存在</source>
            <translation>Alignment station %1 position %2: the %3 node "%4" does not exist in station "%5"</translation>
        </message>
        <message>
            <source>对位工位 %1 与 %2 的寄存器基址块重叠：[%3, %4) 与 [%5, %6)</source>
            <translation>Register base blocks of alignment stations %1 and %2 overlap: [%3, %4) and [%5, %6)</translation>
        </message>
        <message>
            <source>对位工位 %1 的临时区 %2 落在工位 %3 的基址块 [%4, %5) 里</source>
            <translation>Temporary area %2 of alignment station %1 falls inside the base block [%4, %5) of station %3</translation>
        </message>
        <message>
            <source>对位工位 %1 与 %2 共用临时区 %3</source>
            <translation>Alignment stations %1 and %2 share temporary area %3</translation>
        </message>
    </context>
    <context>
        <name>AlignData</name>
        <message>
            <source>对位数据文件写不了：%1（%2）</source>
            <translation>Cannot write alignment data file: %1 (%2)</translation>
        </message>
        <message>
            <source>对位数据文件写入不完整：%1</source>
            <translation>Alignment data file written incompletely: %1</translation>
        </message>
        <message>
            <source>对位数据文件提交失败：%1（%2）</source>
            <translation>Failed to commit alignment data file: %1 (%2)</translation>
        </message>
        <message>
            <source>%1 的格式版本 %2 比本程序认得的 %3 新，请用更新版本的程序打开</source>
            <translation>%1 has format version %2, newer than this program's %3; open it with a newer version</translation>
        </message>
        <message>
            <source>%1 的文件种类是「%2」，应为「%3」</source>
            <translation>%1 has file kind "%2", expected "%3"</translation>
        </message>
        <message>
            <source>对位数据文件打不开：%1（%2）</source>
            <translation>Cannot open alignment data file: %1 (%2)</translation>
        </message>
        <message>
            <source>对位数据文件不是合法 JSON 对象：%1（%2 @%3）</source>
            <translation>Alignment data file is not a valid JSON object: %1 (%2 @%3)</translation>
        </message>
        <message>
            <source>对位数据文件 %1 里 %2 不是有限数，拒绝写入</source>
            <translation>In alignment data file %1, %2 is not a finite number; refusing to write</translation>
        </message>
        <message>
            <source>对位数据文件 %1 是更新版本（格式 %2）的程序存的，本程序（格式 %3）不覆盖它</source>
            <translation>Alignment data file %1 was saved by a newer program (format %2); this program (format %3) will not overwrite it</translation>
        </message>
        <message>
            <source>对位数据目录建不了：%1</source>
            <translation>Cannot create alignment data folder: %1</translation>
        </message>
        <message>
            <source>删不掉链接：%1</source>
            <translation>Cannot delete link: %1</translation>
        </message>
        <message>
            <source>删不掉文件（是否被别的程序打开？）：%1</source>
            <translation>Cannot delete file (is it open in another program?): %1</translation>
        </message>
        <message>
            <source>删不掉目录（是否被别的程序占用？）：%1</source>
            <translation>Cannot delete directory (is it in use by another program?): %1</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>对位数据目录 %1 上次整套写入中断，正式目录删不掉，旧数据在 %2，请人工核对</source>
            <translation>Alignment data directory %1: the last full write was interrupted and the live directory cannot be removed; the old data is in %2, please check manually</translation>
        </message>
        <message>
            <source>对位数据目录 %1 上次整套写入中断，旧数据在 %2 但改不回去（是否被占用？）</source>
            <translation>Alignment data directory %1: the last full write was interrupted; the old data is in %2 but cannot be renamed back (in use?)</translation>
        </message>
        <message>
            <source>对位数据目录 %1 上次整套写入中断，已恢复为写入前的数据</source>
            <translation>The last full write of alignment data folder %1 was interrupted; restored the data from before the write</translation>
        </message>
        <message>
            <source>对位数据目录 %1 缺 products.json 却有其它文件，旁边的 %2 是上次整套写入前的数据：回滚没有完成，请人工核对后再加载</source>
            <translation>Alignment data directory %1 has no products.json but contains other files, and %2 next to it holds the data from before the last full write: the rollback did not finish, please check manually before loading</translation>
        </message>
        <message>
            <source>BV 导入的对换日志坏了，无法判断对位数据是否完整：%1</source>
            <translation>The BV import swap journal is corrupt, cannot tell whether the alignment data is complete: %1</translation>
        </message>
        <message>
            <source>上次 BV 导入在对换途中中断（%1），对位数据目录 %2 可能新旧混合；请先执行导入恢复（重新导入时也会先自动回滚）</source>
            <translation>The last BV import was interrupted while swapping (%1); alignment data directory %2 may mix old and new data. Run import recovery first (a new import also rolls back automatically first)</translation>
        </message>
        <message>
            <source>对位数据 %1 还没有加载，不能写（先 load，以免用空表覆盖盘上数据）</source>
            <translation>Alignment data %1 has not been loaded and cannot be written (load it first, so an empty table does not overwrite the data on disk)</translation>
        </message>
        <message>
            <source>对位数据 %1 上次加载失败，修好后重新加载才能写（不静默重建，S-CFG-17）：%2</source>
            <translation>Alignment data %1 failed to load last time; fix it and reload before writing (no silent rebuild, S-CFG-17): %2</translation>
        </message>
        <message>
            <source>对位数据 %1 在本程序之外被改过或整套替换过（如 BV 导入），手里是旧快照，不能覆盖；请先重新加载</source>
            <translation>Alignment data %1 was modified or replaced as a whole outside this program (e.g. by a BV import); this is a stale snapshot and must not overwrite it. Reload first</translation>
        </message>
        <message>
            <source>%1 不在，但 calib/ 或 search/ 里有数据：按损坏处理，不当空表（S-CFG-17）</source>
            <translation>%1 is missing, but calib/ or search/ contains data: treated as corrupt, not as an empty table (S-CFG-17)</translation>
        </message>
        <message>
            <source>SearchData 读不了，按空缓存处理：%1</source>
            <translation>Cannot read SearchData, treating it as an empty cache: %1</translation>
        </message>
        <message>
            <source>AlignDataStore::editProducts：编辑回调为空</source>
            <translation>AlignDataStore::editProducts: edit callback is empty</translation>
        </message>
        <message>
            <source>品种只补不删：改前 %1 个，改后 %2 个</source>
            <translation>Products can only be added, not removed: %1 before, %2 after</translation>
        </message>
        <message>
            <source>品种号 %1 超出范围 [0, %2)</source>
            <translation>Product number %1 out of range [0, %2)</translation>
        </message>
        <message>
            <source>补偿号 %1 超出范围 [0, %2)</source>
            <translation>Offset number %1 out of range [0, %2)</translation>
        </message>
        <message>
            <source>品种数 %1 超出范围 [0, %2]</source>
            <translation>Product count %1 out of range [0, %2]</translation>
        </message>
        <message>
            <source>整套写入：品种 %1 个，标定 %2 份，SearchData %3 份，必须一一对应</source>
            <translation>Full write: %1 products, %2 calibrations, %3 SearchData; they must correspond one to one</translation>
        </message>
        <message>
            <source>对位数据目录 %1 是符号链接或联接点：整套替换会破坏链接指向的目录，拒绝；请改成实目录后再写</source>
            <translation>Alignment data directory %1 is a symbolic link or junction: a full replacement would damage the directory it points to, refused; change it to a real directory before writing</translation>
        </message>
        <message>
            <source>对位数据目录 %1 上次整套写入中断，旧数据还在 %2：先加载一次让它恢复，再整套写</source>
            <translation>Alignment data directory %1: the last full write was interrupted and the old data is still in %2. Load once to recover it before a full write</translation>
        </message>
        <message>
            <source>对位数据文件 %1 是更新版本（格式 %2）的程序存的，本程序（格式 %3）不覆盖它所在的整套</source>
            <translation>Alignment data file %1 was saved by a newer program version (format %2); this program (format %3) will not overwrite the set it belongs to</translation>
        </message>
        <message>
            <source>新的对位数据目录就位失败，旧数据也没能改回：旧整套在 %1（下次加载时会自动恢复）</source>
            <translation>The new alignment data directory could not be put in place, and the old data could not be renamed back either: the old set is in %1 (it will be recovered automatically on the next load)</translation>
        </message>
        <message>
            <source>新的对位数据目录就位失败：%1；现有数据未改动</source>
            <translation>The new alignment data directory could not be put in place: %1; existing data unchanged</translation>
        </message>
        <message>
            <source>清不掉上次残留的临时目录：%1</source>
            <translation>Cannot clean up the leftover temporary folder from last time: %1</translation>
        </message>
        <message>
            <source>清不掉上次残留的旧数据目录：%1</source>
            <translation>Cannot clean up the leftover old data folder from last time: %1</translation>
        </message>
        <message>
            <source>对位数据目录改名失败（是否被别的程序占用？）：%1</source>
            <translation>Failed to rename the alignment data folder (is it in use by another program?): %1</translation>
        </message>
    </context>
    <context>
        <name>AlignEngine</name>
        <message>
            <source>对位工位 %1 的引擎已在运行</source>
            <translation>The engine of alignment workstation %1 is already running</translation>
        </message>
        <message>
            <source>对位工位 %1 的引擎上次被强制终止，需重启程序</source>
            <translation>The engine of alignment workstation %1 was force-terminated last time; restart the program</translation>
        </message>
        <message>
            <source>对位工位 %1：PLC 读写、位置端口或运行数据没有接上</source>
            <translation>Alignment workstation %1: PLC I/O, position port or runtime data is not connected</translation>
        </message>
        <message>
            <source>对位工位 %1：导入时标记为不支持的功能 %2</source>
            <translation>Alignment workstation %1: feature %2 was marked unsupported during import</translation>
        </message>
        <message>
            <source>对位工位 %1 的运行数据没有加载成功，引擎不能启动</source>
            <translation>Runtime data of alignment workstation %1 was not loaded; the engine cannot start</translation>
        </message>
        <message>
            <source>对位工位 %1 的品种表为空</source>
            <translation>Product table of alignment workstation %1 is empty</translation>
        </message>
        <message>
            <source>对位工位 %1 的引擎线程起不来</source>
            <translation>Failed to start the engine thread of alignment workstation %1</translation>
        </message>
        <message>
            <source>对位工位 %1 的内部指令只收 FACO，不收 %2</source>
            <translation>Alignment workstation %1 only accepts FACO as an internal command, not %2</translation>
        </message>
        <message>
            <source>对位工位 %1 的引擎没在运行，不能执行内部指令</source>
            <translation>The engine of alignment workstation %1 is not running; internal commands cannot be executed</translation>
        </message>
        <message>
            <source>对位工位 %1 的内部指令排队已满</source>
            <translation>The internal command queue of alignment workstation %1 is full</translation>
        </message>
        <message>
            <source>对位工位 %1 的引擎没在运行，不能做虚拟对象示教</source>
            <translation>Alignment workstation %1: engine is not running, cannot teach the virtual object</translation>
        </message>
        <message>
            <source>下发品种相机参数失败：%1</source>
            <translation>Failed to apply product camera parameters: %1</translation>
        </message>
        <message>
            <source>PLC 通信恢复</source>
            <translation>PLC communication recovered</translation>
        </message>
        <message>
            <source>指令码 %1 的解析分支在 BetterVision 里已注释</source>
            <translation>Command code %1 is commented out in BetterVision</translation>
        </message>
        <message>
            <source>未知指令码 %1</source>
            <translation>Unknown command code %1</translation>
        </message>
        <message>
            <source>指令码 %1 块尾轴位换算失败，按未知指令处理</source>
            <translation>Axis tail of command code %1 cannot be converted; treated as an unknown command</translation>
        </message>
        <message>
            <source>握手失败：特殊握手成功前收到指令码 %1，丢弃</source>
            <translation>Handshake failed: command code %1 received before the special handshake; discarded</translation>
        </message>
        <message>
            <source>PLC 发来视觉主动指令码 %1：只清触发、不回复</source>
            <translation>PLC sent vision-initiated command code %1: trigger cleared, no reply</translation>
        </message>
        <message>
            <source>特殊握手成功前收到 P1≠10 的 FCHK：丢弃、不回复</source>
            <translation>FCHK with P1≠10 received before the special handshake: discarded, no reply</translation>
        </message>
        <message>
            <source>指令 %1（码 %2）未实现</source>
            <translation>Command %1 (code %2) is not implemented</translation>
        </message>
        <message>
            <source>内部指令，不回复 PLC</source>
            <translation>Internal command; no reply to the PLC</translation>
        </message>
        <message>
            <source>停止运行中，本条指令不回复</source>
            <translation>Stopping: no reply for this command</translation>
        </message>
        <message>
            <source>按 BetterVision 不回复：%1</source>
            <translation>No reply, as in BetterVision: %1</translation>
        </message>
        <message>
            <source>数据超出整数化范围，编不出 BK 区</source>
            <translation>Data out of integer range; cannot encode the BK area</translation>
        </message>
        <message>
            <source>对位工位 %1：品种 %2 不存在</source>
            <translation>Alignment workstation %1: product %2 does not exist</translation>
        </message>
        <message>
            <source>当前品种 %1 不存在</source>
            <translation>Current product %1 does not exist</translation>
        </message>
        <message>
            <source>当前品种 %1 含暂不支持的功能：%2</source>
            <translation>Current product %1 contains features not supported yet: %2</translation>
        </message>
        <message>
            <source>品种 %1 在这个位置没有可用的定位模板（定位节点报 Err:%2：品种模板里没有这个品种，或它的模板训练没成功）</source>
            <translation>Product %1 has no usable locating template at this position (the locating node reported Err:%2: the product templates do not include this product, or its template failed to train)</translation>
        </message>
        <message>
            <source>[位置%1]</source>
            <translation>[Position %1]</translation>
        </message>
        <message>
            <source>PLC 通信失败（%1）：%2</source>
            <translation>PLC communication failed (%1): %2</translation>
        </message>
        <message>
            <source>FCHK 的 P1 = %1（不是 10）：按 BetterVision 不回复</source>
            <translation>FCHK P1 = %1 (not 10): no reply, as in BetterVision</translation>
        </message>
        <message>
            <source>品种号 %1 不存在</source>
            <translation>Product %1 does not exist</translation>
        </message>
        <message>
            <source>品种 %1 含暂不支持的功能，不能切换</source>
            <translation>Product %1 contains features not supported yet; cannot switch</translation>
        </message>
        <message>
            <source>切换到品种 %1</source>
            <translation>Switched to product %1</translation>
        </message>
        <message>
            <source>停止运行，品种相机参数没有下发完</source>
            <translation>Stopped; product camera parameters were not fully applied</translation>
        </message>
        <message>
            <source>品种相机参数：相机 %1 没有映射到任何位置，跳过</source>
            <translation>Product camera parameters: camera %1 is not mapped to any position; skipped</translation>
        </message>
        <message>
            <source>FSSV 的品种号 %1 超出范围</source>
            <translation>FSSV product number %1 is out of range</translation>
        </message>
        <message>
            <source>读备用轴位失败：%1</source>
            <translation>Failed to read the backup axis position: %1</translation>
        </message>
        <message>
            <source>精度 X/Y/D = %1 / %2 / %3</source>
            <translation>Precision X/Y/D = %1 / %2 / %3</translation>
        </message>
        <message>
            <source>次数 %1 不在 1..%2</source>
            <translation>Count %1 is not within 1..%2</translation>
        </message>
        <message>
            <source>补偿号 %1 超出范围</source>
            <translation>Offset index %1 is out of range</translation>
        </message>
        <message>
            <source>补偿 %1 / %2 / %3 超出上限 %4 / %5 / %6</source>
            <translation>Offset %1 / %2 / %3 exceeds the limit %4 / %5 / %6</translation>
        </message>
        <message>
            <source>SearchData 落盘失败：%1</source>
            <translation>Failed to save SearchData: %1</translation>
        </message>
        <message>
            <source>要拍的位置为空</source>
            <translation>No position to capture</translation>
        </message>
        <message>
            <source>位置号超出范围（位置数 %1）</source>
            <translation>Position number out of range (position count %1)</translation>
        </message>
        <message>
            <source>位置没有映射工位或定位节点</source>
            <translation>Position has no mapped station or locating node</translation>
        </message>
        <message>
            <source>切曝光参数错误（起始候补 %1），本次不切曝光</source>
            <translation>Exposure switch parameter error (start candidate %1); exposure not switched this time</translation>
        </message>
        <message>
            <source>停止运行，切曝光中止</source>
            <translation>Stopped; exposure switching aborted</translation>
        </message>
        <message>
            <source>[位置%1]相机曝光设置失败：%2</source>
            <translation>[Position %1] Failed to set camera exposure: %2</translation>
        </message>
        <message>
            <source>获取平台当前轴位失败：%1</source>
            <translation>Failed to get the current platform axis position: %1</translation>
        </message>
        <message>
            <source>读跨 PC 目标（临时区 %1）失败：%2</source>
            <translation>Failed to read the cross-PC target (temp area %1): %2</translation>
        </message>
        <message>
            <source>跨 PC 目标块长度不对</source>
            <translation>Cross-PC target block has the wrong length</translation>
        </message>
        <message>
            <source>跨 PC 目标组数 %1 超出临时区（最多 %2 组）</source>
            <translation>Cross-PC target count %1 exceeds the temp area (at most %2 groups)</translation>
        </message>
        <message>
            <source>跨 PC 读回的目标位置号 %1 不在 [%2, %3)</source>
            <translation>Cross-PC target position %1 read back is not in [%2, %3)</translation>
        </message>
        <message>
            <source>跨 PC：从临时区读到 %1 组目标图像坐标</source>
            <translation>Cross-PC: read %1 group(s) of target image coordinates from the temp area</translation>
        </message>
        <message>
            <source>跨 PC：从临时区读到 %1 组目标平台坐标</source>
            <translation>Cross-PC: read %1 group(s) of target platform coordinates from the temp area</translation>
        </message>
        <message>
            <source>扩展号 %1 超出扩展数 %2</source>
            <translation>Extension index %1 exceeds the extension count %2</translation>
        </message>
        <message>
            <source>目标位置 %1 的平台坐标换算不出</source>
            <translation>Platform coordinate of target position %1 cannot be computed</translation>
        </message>
        <message>
            <source>数据超出整数化范围，编不出临时区</source>
            <translation>Value out of integer range; cannot encode the temp area</translation>
        </message>
        <message>
            <source>位置 P1 = %1 超出位置数</source>
            <translation>Position P1 = %1 exceeds the position count</translation>
        </message>
        <message>
            <source>候补没开时模板 P2 只能是 1（收到 %1）</source>
            <translation>With candidates off the template P2 must be 1 (got %1)</translation>
        </message>
        <message>
            <source>相对图像中心的偏差 (%1, %2) 超出图像</source>
            <translation>Offset from the image center (%1, %2) is outside the image</translation>
        </message>
        <message>
            <source>位置 %1 没有图像尺寸</source>
            <translation>Position %1 has no image size</translation>
        </message>
        <message>
            <source>像点 (%1, %2) 超出图像 %3 × %4</source>
            <translation>Image point (%1, %2) is outside the %3 × %4 image</translation>
        </message>
        <message>
            <source>类型 P1 = %1 或位置 P2 = %2 不对</source>
            <translation>Type P1 = %1 or position P2 = %2 is invalid</translation>
        </message>
        <message>
            <source>位置 %1 的平台坐标换算不出</source>
            <translation>Platform coordinate of position %1 cannot be computed</translation>
        </message>
        <message>
            <source>FGOW 的位置 P1 = %1 超出位置数</source>
            <translation>FGOW position P1 = %1 exceeds the position count</translation>
        </message>
        <message>
            <source>位置码 P2 = %1 不支持</source>
            <translation>Position code P2 = %1 is not supported</translation>
        </message>
        <message>
            <source>FSPE 的位置码 P2 = %1 不支持</source>
            <translation>FSPE position code P2 = %1 is not supported</translation>
        </message>
        <message>
            <source>FSPE 参数不对：类型 %1、候补 %2、位置数 %3</source>
            <translation>Invalid FSPE parameters: type %1, candidate %2, position count %3</translation>
        </message>
        <message>
            <source>FSPE 切曝光时相机不在线</source>
            <translation>FSPE: camera offline while switching exposure</translation>
        </message>
        <message>
            <source>FSPE 切曝光失败</source>
            <translation>FSPE: failed to switch exposure</translation>
        </message>
        <message>
            <source>工位号 %1 超出 0..%2</source>
            <translation>Workstation number %1 is outside 0..%2</translation>
        </message>
        <message>
            <source>FCPI：没有接显示切换的监听（工位 %1）</source>
            <translation>FCPI: no display-switch listener attached (workstation %1)</translation>
        </message>
        <message>
            <source>大品种号 %1 超出品种数 %2</source>
            <translation>Family number %1 exceeds the product count %2</translation>
        </message>
        <message>
            <source>小品种号 %1 超出范围（单层只有 1 个）</source>
            <translation>Child number %1 is out of range (single layer has only 1)</translation>
        </message>
        <message>
            <source>大品种号 %1 超出 %2</source>
            <translation>Family number %1 exceeds %2</translation>
        </message>
        <message>
            <source>小品种号 %1 超出 %2</source>
            <translation>Child number %1 exceeds %2</translation>
        </message>
        <message>
            <source>品种模板动作（%1 → %2）没有监听，定位模板未同步</source>
            <translation>Product template action (%1 → %2) has no listener; locating templates not synchronized</translation>
        </message>
        <message>
            <source>品种 %1 → %2 的定位模板没同步成：%3</source>
            <translation>Location templates for product %1 → %2 were not synced: %3</translation>
        </message>
        <message>
            <source>等品种 %1 → %2 的定位模板同步超过 %3 ms</source>
            <translation>Waited more than %3 ms for the location templates of product %1 → %2 to sync</translation>
        </message>
        <message>
            <source>复制品种：源与目的一边是整个大品种、一边是单个小品种</source>
            <translation>Copy product: one side is a whole family and the other a single child</translation>
        </message>
        <message>
            <source>大品种号 %1 不存在</source>
            <translation>Family number %1 does not exist</translation>
        </message>
        <message>
            <source>品种名长度 %1 超出 0..%2</source>
            <translation>Product name length %1 is outside 0..%2</translation>
        </message>
        <message>
            <source>读品种名失败：%1</source>
            <translation>Failed to read the product name: %1</translation>
        </message>
        <message>
            <source>品种改名：%1</source>
            <translation>Product renamed: %1</translation>
        </message>
        <message>
            <source>位置端口回的结果个数不对</source>
            <translation>The position port returned a wrong number of results</translation>
        </message>
        <message>
            <source>第 %1 个移动 / 旋转位置搜索失败</source>
            <translation>Search failed at move / rotate position %1</translation>
        </message>
        <message>
            <source>标定类型 %1 不支持</source>
            <translation>Calibration type %1 is not supported</translation>
        </message>
        <message>
            <source>标定类型 %1 归 P6，P1 未实现</source>
            <translation>Calibration type %1 belongs to P6 and is not implemented in P1</translation>
        </message>
        <message>
            <source>标定号 %1 超出范围</source>
            <translation>Calibration index %1 is out of range</translation>
        </message>
        <message>
            <source>分离工位只能标定对象相机的位置</source>
            <translation>A separated workstation can only calibrate object camera positions</translation>
        </message>
        <message>
            <source>位置没有映射工位或标定定位节点</source>
            <translation>Position has no workstation or calibration locate node mapped</translation>
        </message>
        <message>
            <source>标定参数含暂不支持的功能（畸变校正或非模板标定）</source>
            <translation>Calibration parameters contain features not supported yet (distortion correction or non-template calibration)</translation>
        </message>
        <message>
            <source>标定参数非法（%1）</source>
            <translation>Invalid calibration parameters (%1)</translation>
        </message>
        <message>
            <source>开始标定：位置 %1，基准轴位 (%2, %3, %4)</source>
            <translation>Calibration started: position %1, base axis (%2, %3, %4)</translation>
        </message>
        <message>
            <source>旋转中心求精失败（%1）</source>
            <translation>Rotation center refinement failed (%1)</translation>
        </message>
        <message>
            <source>旋转中心求精 %1：B = (%2, %3)，增量 (%4, %5)</source>
            <translation>Rotation center refinement %1: B = (%2, %3), increment (%4, %5)</translation>
        </message>
        <message>
            <source>标定评价：%1</source>
            <translation>Calibration evaluation: %1</translation>
        </message>
        <message>
            <source>标定诊断：共发现 %1 项异常</source>
            <translation>Calibration diagnosis: %1 issue(s) found</translation>
        </message>
        <message>
            <source>虚拟位置拷贝的目的槽 %1 不存在</source>
            <translation>Destination slot %1 of the virtual position copy does not exist</translation>
        </message>
        <message>
            <source>标定虚拟位置拷贝：槽 %1 → 槽 %2</source>
            <translation>Calibration virtual position copy: slot %1 → slot %2</translation>
        </message>
        <message>
            <source>标定完成：位置 %1，B = (%2, %3)</source>
            <translation>Calibration finished: position %1, B = (%2, %3)</translation>
        </message>
        <message>
            <source>复制标定信息失败：%1 → %2</source>
            <translation>Copy calibration failed: %1 -&gt; %2</translation>
        </message>
        <message>
            <source>复制标定信息：%1 → %2</source>
            <translation>Copied calibration: %1 -&gt; %2</translation>
        </message>
        <message>
            <source>位置码 P1 = %1 不支持</source>
            <translation>Position code P1 = %1 is not supported</translation>
        </message>
        <message>
            <source>%1 的位置码 P1 = %2 不支持</source>
            <translation>Position code P1 = %2 of %1 is not supported</translation>
        </message>
        <message>
            <source>FCNT 的位置码 P1 = %1 不支持</source>
            <translation>FCNT position code P1 = %1 is not supported</translation>
        </message>
        <message>
            <source>分离时目标位置超出范围</source>
            <translation>Target position out of range in separated mode</translation>
        </message>
        <message>
            <source>FCNO 的位置码 P1 = %1 不支持</source>
            <translation>FCNO position code P1 = %1 is not supported</translation>
        </message>
        <message>
            <source>成功</source>
            <translation>Success</translation>
        </message>
        <message>
            <source>平台位置数错误</source>
            <translation>Platform position count error</translation>
        </message>
        <message>
            <source>品种号超出范围</source>
            <translation>Product index out of range</translation>
        </message>
        <message>
            <source>品种数据为空</source>
            <translation>Product data is empty</translation>
        </message>
        <message>
            <source>品种数据异常</source>
            <translation>Product data error</translation>
        </message>
        <message>
            <source>品种保存失败</source>
            <translation>Failed to save product</translation>
        </message>
        <message>
            <source>补偿号错误</source>
            <translation>Offset index error</translation>
        </message>
        <message>
            <source>产品尺寸为空</source>
            <translation>Product size is empty</translation>
        </message>
        <message>
            <source>标定信息为空</source>
            <translation>Calibration data is empty</translation>
        </message>
        <message>
            <source>标定参数获取失败</source>
            <translation>Failed to get calibration parameters</translation>
        </message>
        <message>
            <source>标定索引错误</source>
            <translation>Calibration index error</translation>
        </message>
        <message>
            <source>对象定位工具无效</source>
            <translation>Object locating tool is invalid</translation>
        </message>
        <message>
            <source>目标定位工具无效</source>
            <translation>Target locating tool is invalid</translation>
        </message>
        <message>
            <source>标定定位工具无效</source>
            <translation>Calibration locate tool is invalid</translation>
        </message>
        <message>
            <source>大品种号超出范围</source>
            <translation>Family product number out of range</translation>
        </message>
        <message>
            <source>小品种号超出范围</source>
            <translation>Child product number out of range</translation>
        </message>
        <message>
            <source>全部品种号超出范围</source>
            <translation>Global product number out of range</translation>
        </message>
        <message>
            <source>新建品种失败</source>
            <translation>Failed to create a product</translation>
        </message>
        <message>
            <source>大品种清空失败</source>
            <translation>Failed to clear the family product</translation>
        </message>
        <message>
            <source>小品种清空失败</source>
            <translation>Failed to clear the child product</translation>
        </message>
        <message>
            <source>品种复制失败</source>
            <translation>Failed to copy the product</translation>
        </message>
        <message>
            <source>品种名长度超出范围</source>
            <translation>Product name length out of range</translation>
        </message>
        <message>
            <source>对象产品尺寸超差</source>
            <translation>Object product size out of tolerance</translation>
        </message>
        <message>
            <source>目标产品尺寸超差</source>
            <translation>Target product size out of tolerance</translation>
        </message>
        <message>
            <source>对象产品角度超差</source>
            <translation>Object product angle out of tolerance</translation>
        </message>
        <message>
            <source>目标产品角度超差</source>
            <translation>Target product angle out of tolerance</translation>
        </message>
        <message>
            <source>对象相对图像中心的偏差超出图像</source>
            <translation>Object offset from the image center is outside the image</translation>
        </message>
        <message>
            <source>像点超出图像</source>
            <translation>Image point is outside the image</translation>
        </message>
        <message>
            <source>目标相对图像中心的偏差超出图像</source>
            <translation>Target offset from the image center is outside the image</translation>
        </message>
        <message>
            <source>定位失败</source>
            <translation>Locating failed</translation>
        </message>
        <message>
            <source>标定定位失败</source>
            <translation>Calibration locate failed</translation>
        </message>
        <message>
            <source>设置虚拟 Mark 失败</source>
            <translation>Failed to set the virtual Mark</translation>
        </message>
        <message>
            <source>相机未在采集</source>
            <translation>Camera is not grabbing</translation>
        </message>
        <message>
            <source>相机采集超时</source>
            <translation>Camera grab timed out</translation>
        </message>
        <message>
            <source>相机掉线</source>
            <translation>Camera offline</translation>
        </message>
        <message>
            <source>相机采集失败</source>
            <translation>Camera grab failed</translation>
        </message>
        <message>
            <source>相机曝光设置失败</source>
            <translation>Failed to set camera exposure</translation>
        </message>
        <message>
            <source>获取平台轴位失败（缓存为空）</source>
            <translation>Failed to get platform axis position (cache empty)</translation>
        </message>
        <message>
            <source>通信发送失败</source>
            <translation>Communication send failed</translation>
        </message>
        <message>
            <source>通信接收超时</source>
            <translation>Communication receive timed out</translation>
        </message>
        <message>
            <source>寄存器数据打包失败</source>
            <translation>Failed to pack register data</translation>
        </message>
        <message>
            <source>寄存器读取数据解析失败</source>
            <translation>Failed to parse register read data</translation>
        </message>
        <message>
            <source>寄存器写入失败</source>
            <translation>Register write failed</translation>
        </message>
        <message>
            <source>接收的远程目标位置号不正确</source>
            <translation>Remote target position number received is invalid</translation>
        </message>
        <message>
            <source>指令参数错误</source>
            <translation>Command parameter error</translation>
        </message>
        <message>
            <source>通信指令不存在</source>
            <translation>Communication command does not exist</translation>
        </message>
        <message>
            <source>未开启全局靶标标定</source>
            <translation>Global calibration target calibration is not enabled</translation>
        </message>
        <message>
            <source>标定计算失败</source>
            <translation>Calibration computation failed</translation>
        </message>
        <message>
            <source>关联模板未开启</source>
            <translation>Associated template is not enabled</translation>
        </message>
        <message>
            <source>求精需移动轴位置数量错误</source>
            <translation>Wrong number of axis positions for refinement</translation>
        </message>
        <message>
            <source>获取标定时平台各轴的移动位置失败</source>
            <translation>Failed to get platform axis move positions for calibration</translation>
        </message>
        <message>
            <source>执行对象标准基准计算失败</source>
            <translation>Object bench calibration computation failed</translation>
        </message>
        <message>
            <source>标定拷贝位置数据错误</source>
            <translation>Calibration copy position data error</translation>
        </message>
        <message>
            <source>目标未定位成功</source>
            <translation>Target not located</translation>
        </message>
        <message>
            <source>对象未定位成功</source>
            <translation>Object not located</translation>
        </message>
        <message>
            <source>平台移动量超限</source>
            <translation>Platform movement exceeds the limit</translation>
        </message>
        <message>
            <source>标定结果为空</source>
            <translation>Calibration result is empty</translation>
        </message>
        <message>
            <source>标定信息无效</source>
            <translation>Calibration info is invalid</translation>
        </message>
        <message>
            <source>对象图像坐标定位失败</source>
            <translation>Object image locate failed</translation>
        </message>
        <message>
            <source>目标图像坐标定位失败</source>
            <translation>Target image locate failed</translation>
        </message>
        <message>
            <source>对象平台坐标计算失败</source>
            <translation>Object platform coordinate computation failed</translation>
        </message>
        <message>
            <source>对象平台坐标重构点计算失败</source>
            <translation>Object platform coordinate reconstruction failed</translation>
        </message>
        <message>
            <source>对象补偿计算失败</source>
            <translation>Object compensation computation failed</translation>
        </message>
        <message>
            <source>目标平台坐标计算失败</source>
            <translation>Target platform coordinate computation failed</translation>
        </message>
        <message>
            <source>目标平台坐标重构点计算失败</source>
            <translation>Target platform coordinate reconstruction failed</translation>
        </message>
        <message>
            <source>平台偏差计算失败</source>
            <translation>Platform offset computation failed</translation>
        </message>
        <message>
            <source>对位精度不是正数</source>
            <translation>Alignment precision is not positive</translation>
        </message>
        <message>
            <source>设置最多对位次数失败</source>
            <translation>Failed to set the maximum alignment count</translation>
        </message>
        <message>
            <source>补偿超出上限</source>
            <translation>Offset exceeds the limit</translation>
        </message>
        <message>
            <source>设置补偿失败</source>
            <translation>Failed to set offset</translation>
        </message>
        <message>
            <source>目标补偿功能未开启</source>
            <translation>Target offset function is not enabled</translation>
        </message>
        <message>
            <source>Mark 平台坐标无效</source>
            <translation>Mark platform coordinate is invalid</translation>
        </message>
        <message>
            <source>限定次数内未达到对位精度</source>
            <translation>Alignment precision not reached within the allowed count</translation>
        </message>
        <message>
            <source>停止运行，指令中断</source>
            <translation>Run stopped; command interrupted</translation>
        </message>
        <message>
            <source>功能尚未实现</source>
            <translation>Feature not implemented yet</translation>
        </message>
        <message>
            <source>手动选点没有完成</source>
            <translation>Manual pick was not completed</translation>
        </message>
        <message>
            <source>位置没有映射工位或对象定位节点</source>
            <translation>Position has no workstation or object locate node mapped</translation>
        </message>
        <message>
            <source>位置数 %1 与目标对象分离的组合没有对应的对位方式</source>
            <translation>No alignment mode matches %1 positions with this target/object separation</translation>
        </message>
        <message>
            <source>对位输入的槽数与位置数 %1 不一致</source>
            <translation>Alignment input slot count does not match position count %1</translation>
        </message>
        <message>
            <source>品种 %1 没有标定数据</source>
            <translation>Product %1 has no calibration data</translation>
        </message>
        <message>
            <source>标定槽 %1 不存在</source>
            <translation>Calibration slot %1 does not exist</translation>
        </message>
        <message>
            <source>标定槽 %1 还没有有效的标定结果</source>
            <translation>Calibration slot %1 has no valid calibration result yet</translation>
        </message>
        <message>
            <source>对象位置 %1 没有定位成功</source>
            <translation>Object position %1 was not located</translation>
        </message>
        <message>
            <source>目标位置 %1 没有定位成功</source>
            <translation>Target position %1 was not located</translation>
        </message>
        <message>
            <source>[位置%1]对象图像坐标转平台坐标失败（%2），按 BetterVision 沿用旧值</source>
            <translation>[Position %1] object image-to-platform conversion failed (%2); keeping the old value as BetterVision does</translation>
        </message>
        <message>
            <source>对象辅助点重构：%1 个交点求不出（辅助线重合或平行），这些位置保持原主点</source>
            <translation>Object auxiliary-point reconstruction: %1 intersection(s) could not be found (auxiliary lines coincide or are parallel); those positions keep their original main points</translation>
        </message>
        <message>
            <source>目标辅助点重构：%1 个交点求不出（辅助线重合或平行），这些位置保持原主点</source>
            <translation>Target auxiliary-point reconstruction: %1 intersection(s) could not be found (auxiliary lines coincide or are parallel); those positions keep their original main points</translation>
        </message>
        <message>
            <source>目标位置 %1：%2</source>
            <translation>Target position %1: %2</translation>
        </message>
        <message>
            <source>位置没有映射工位或目标定位节点</source>
            <translation>Position has no mapped station or target locate node</translation>
        </message>
        <message>
            <source>不分离工位开着位置虚拟总开关：BetterVision 对位分派没有对应的情形</source>
            <translation>Non-separated workstation with the position virtual master switch on: BetterVision alignment dispatch has no matching case</translation>
        </message>
        <message>
            <source>位置虚拟只支持目标对象分离 8 位置（当前 %1 位）</source>
            <translation>Position virtual only supports 8 separated target/object positions (current: %1)</translation>
        </message>
        <message>
            <source>对象产品尺寸 L1 / W1 必须为正（%1 / %2）</source>
            <translation>Object product size L1 / W1 must be positive (%1 / %2)</translation>
        </message>
        <message>
            <source>目标产品尺寸 L2 / W2 必须为正（%1 / %2）</source>
            <translation>Target product size L2 / W2 must be positive (%1 / %2)</translation>
        </message>
        <message>
            <source>对象位置虚拟模式 %1 非法</source>
            <translation>Object position virtual mode %1 is invalid</translation>
        </message>
        <message>
            <source>目标位置虚拟模式 %1 非法</source>
            <translation>Target position virtual mode %1 is invalid</translation>
        </message>
        <message>
            <source>对位分派 Case3（位置虚拟）：对象模式 %1、目标模式 %2</source>
            <translation>Alignment dispatch Case3 (position virtual): object mode %1, target mode %2</translation>
        </message>
        <message>
            <source>对象按产品尺寸补角点失败</source>
            <translation>Failed to complete object corners from the product size</translation>
        </message>
        <message>
            <source>对象位置虚拟：模式 %1，按 L1 = %2、W1 = %3 补出另两角</source>
            <translation>Object position virtual: mode %1, the other two corners completed with L1 = %2, W1 = %3</translation>
        </message>
        <message>
            <source>目标位置 %1：跨 PC 读回的平台坐标缺失</source>
            <translation>Target position %1: cross-PC platform coordinate is missing</translation>
        </message>
        <message>
            <source>目标按产品尺寸补角点失败</source>
            <translation>Failed to complete target corners from the product size</translation>
        </message>
        <message>
            <source>目标位置虚拟：模式 %1，按 L2 = %2、W2 = %3 补出另两角</source>
            <translation>Target position virtual: mode %1, the other two corners completed with L2 = %2, W2 = %3</translation>
        </message>
        <message>
            <source>八字补偿：%1</source>
            <translation>Eight-shape compensation: %1</translation>
        </message>
        <message>
            <source>八字补偿：目标距离 %1、对象距离 %2、ΔY %3</source>
            <translation>Eight-shape compensation: target distance %1, object distance %2, ΔY %3</translation>
        </message>
        <message>
            <source>绝对目标基准轴位的下标越界</source>
            <translation>Absolute target base axis index out of range</translation>
        </message>
        <message>
            <source>输出换算失败（%1）</source>
            <translation>Output conversion failed (%1)</translation>
        </message>
        <message>
            <source>对位计算[%1]：P=%2 C=%3 O=%4 A=%5%6%7（分支 %8）</source>
            <translation>Alignment calculation [%1]: P=%2 C=%3 O=%4 A=%5%6%7 (branch %8)</translation>
        </message>
        <message>
            <source>（已补偿）</source>
            <translation> (compensated)</translation>
        </message>
        <message>
            <source>（居中基准）</source>
            <translation> (centering reference)</translation>
        </message>
        <message>
            <source>下发目标轴位 %1 失败：%2</source>
            <translation>Failed to send target axis %1: %2</translation>
        </message>
        <message>
            <source>PLC 回复走位失败</source>
            <translation>PLC reported move failure</translation>
        </message>
        <message>
            <source>等待平台到位超时（%1 ms）</source>
            <translation>Timed out waiting for the platform to arrive (%1 ms)</translation>
        </message>
        <message>
            <source>等待平台到位时停止运行</source>
            <translation>Stopped while waiting for the platform to arrive</translation>
        </message>
        <message>
            <source>等待平台到位时通信失败：%1</source>
            <translation>Communication failed while waiting for the platform to arrive: %1</translation>
        </message>
        <message>
            <source>固定目标验证中，FACO 不回复</source>
            <translation>Fixed target check in progress; FACO does not reply</translation>
        </message>
        <message>
            <source>请先保证目标搜索成功</source>
            <translation>Please make sure the target is located first</translation>
        </message>
        <message>
            <source>请确认对象搜索成功</source>
            <translation>Please make sure the object is located</translation>
        </message>
        <message>
            <source>平台偏差 %1 超出防撞限位</source>
            <translation>Platform offset %1 exceeds the collision limits</translation>
        </message>
        <message>
            <source>数据超出整数化范围，编不出 MOVE_POS</source>
            <translation>Data out of integer range; cannot encode MOVE_POS</translation>
        </message>
        <message>
            <source>对位成功需再移动：一次对位精度未达</source>
            <translation>Alignment succeeded but needs another move: single-alignment precision not reached</translation>
        </message>
        <message>
            <source>最多对位次数 %1 小于 0</source>
            <translation>Maximum alignment times %1 is less than 0</translation>
        </message>
        <message>
            <source>迭代决策失败</source>
            <translation>Iteration decision failed</translation>
        </message>
        <message>
            <source>平台偏差 %1 超出防撞限位，不下发</source>
            <translation>Platform offset %1 exceeds the collision limits; not sent</translation>
        </message>
        <message>
            <source>数据超出整数化范围，编不出备份区</source>
            <translation>Data out of integer range; cannot encode the backup area</translation>
        </message>
        <message>
            <source>对位成功，次数 %1</source>
            <translation>Alignment succeeded, times %1</translation>
        </message>
        <message>
            <source>%1 次内未达到对位精度</source>
            <translation>Alignment precision not reached within %1 times</translation>
        </message>
        <message>
            <source>闭环对位没有结束</source>
            <translation>Closed-loop alignment did not finish</translation>
        </message>
        <message>
            <source>多目标：用第 %1 组目标</source>
            <translation>Multi-target: using target group %1</translation>
        </message>
        <message>
            <source>分区域补偿：结果槽不足两个</source>
            <translation>Regional offset: fewer than two result slots</translation>
        </message>
        <message>
            <source>分区域补偿配置非法（行 %1 × 列 %2）</source>
            <translation>Regional offset configuration is invalid (rows %1 × columns %2)</translation>
        </message>
        <message>
            <source>分区域补偿：中点 (%1, %2) → 第 %3 组</source>
            <translation>Regional offset: midpoint (%1, %2) → group %3</translation>
        </message>
        <message>
            <source>居中基准对位失败</source>
            <translation>Centering reference alignment failed</translation>
        </message>
        <message>
            <source>居中基准：基准偏差 %1，基准绝对位 (%2, %3, %4)</source>
            <translation>Centering reference: reference offset %1, reference absolute position (%2, %3, %4)</translation>
        </message>
        <message>
            <source>数据超出整数化范围，编不出 Bench 区</source>
            <translation>Data exceeds the integer range; cannot encode the Bench area</translation>
        </message>
        <message>
            <source>多目标第 %1 组目标没有定位成功</source>
            <translation>Target group %1 of multi-target was not located successfully</translation>
        </message>
        <message>
            <source>第 %1 组平台偏差 %2 超出防撞限位</source>
            <translation>Platform offset %2 of group %1 exceeds the anti-collision limit</translation>
        </message>
        <message>
            <source>FMCO 组数为 0：按 BetterVision 回复成功、0 组</source>
            <translation>FMCO group count is 0: replying success with 0 groups as BetterVision does</translation>
        </message>
        <message>
            <source>数据超出整数化范围，编不出 FMCO 的临时区</source>
            <translation>Data exceeds the integer range; cannot encode the FMCO temporary area</translation>
        </message>
        <message>
            <source>FMCO：%1 组，补偿号停在 %2</source>
            <translation>FMCO: %1 groups, offset index stays at %2</translation>
        </message>
        <message>
            <source>目标固定补偿只在目标对象分离的工位上求取</source>
            <translation>Target fixed offset can only be computed on workstations with separate target and object</translation>
        </message>
        <message>
            <source>对象位置 %1 换算失败</source>
            <translation>Conversion of object position %1 failed</translation>
        </message>
        <message>
            <source>目标位置 %1 换算失败</source>
            <translation>Conversion of target position %1 failed</translation>
        </message>
        <message>
            <source>[位置%1]取不到图像尺寸：%2</source>
            <translation>[Position %1] Image size unavailable: %2</translation>
        </message>
        <message>
            <source>请开启二维码关联标定（关联标定归 P6）</source>
            <translation>Please enable QR-code associated calibration (associated calibration belongs to P6)</translation>
        </message>
        <message>
            <source>当前品种没有开启目标固定补偿</source>
            <translation>The current product does not have target fixed offset enabled</translation>
        </message>
        <message>
            <source>目标固定补偿组号 %1 不在 1..%2</source>
            <translation>Target fixed offset group %1 is not in 1..%2</translation>
        </message>
        <message>
            <source>目标固定补偿第 %1 组 = (%2, %3, %4)</source>
            <translation>Target fixed offset group %1 = (%2, %3, %4)</translation>
        </message>
        <message>
            <source>FAFO 的步骤 P1 = %1 不支持</source>
            <translation>FAFO step P1 = %1 is not supported</translation>
        </message>
        <message>
            <source>尺寸复核结果落盘失败：%1</source>
            <translation>Failed to save the size-check result: %1</translation>
        </message>
        <message>
            <source>目标</source>
            <translation>target</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>%1尺寸复核：检查组 %2 不存在，不执行检查</source>
            <translation>%1 size check: check group %2 does not exist; check skipped</translation>
        </message>
        <message>
            <source>%1点未全部拍照完成，不执行尺寸检查</source>
            <translation>%1 marks are not all captured; size check skipped</translation>
        </message>
        <message>
            <source>%1尺寸复核：平台坐标换算不出，不执行检查</source>
            <translation>%1 size check: platform coordinates cannot be computed; check skipped</translation>
        </message>
        <message>
            <source>%1产品尺寸信息 模式:%2, 标准:[%3], 实测:[%4], 阈值:%5, 结果:%6</source>
            <translation>%1 product size mode:%2, standard:[%3], measured:[%4], threshold:%5, result:%6</translation>
        </message>
        <message>
            <source>%1尺寸超差：实测 [%2]，标准 [%3]，阈值 %4</source>
            <translation>%1 size out of tolerance: measured [%2], standard [%3], threshold %4</translation>
        </message>
        <message>
            <source>角度超差：实测 [%1]，标准 [%2]，阈值 %3</source>
            <translation>Angle out of tolerance: measured [%1], standard [%2], threshold %3</translation>
        </message>
        <message>
            <source>两位置角度超差：实测 %1°，标准 %2°，阈值 %3°</source>
            <translation>Two-position angle out of tolerance: measured %1°, standard %2°, threshold %3°</translation>
        </message>
        <message>
            <source>操作员取消</source>
            <translation>cancelled by the operator</translation>
        </message>
        <message>
            <source>等待超过 %1 ms</source>
            <translation>waited more than %1 ms</translation>
        </message>
        <message>
            <source>停止运行</source>
            <translation>stopped</translation>
        </message>
        <message>
            <source>写手动搜索标志失败：%1</source>
            <translation>Failed to write the manual-search flag: %1</translation>
        </message>
        <message>
            <source>手动选点界面没有接上</source>
            <translation>Manual pick UI is not attached</translation>
        </message>
        <message>
            <source>手动选点界面不可用：%1</source>
            <translation>Manual pick UI is unavailable: %1</translation>
        </message>
        <message>
            <source>[位置%1]定位失败，请求手动选点（请求号 %2）</source>
            <translation>[Position %1] locating failed; requesting a manual pick (request %2)</translation>
        </message>
        <message>
            <source>手动选点没选成：%1</source>
            <translation>Manual pick not completed: %1</translation>
        </message>
        <message>
            <source>[位置%1]手动选点 (%2, %3)</source>
            <translation>[Position %1] manual pick (%2, %3)</translation>
        </message>
        <message>
            <source>FVAS：品种 %1 虚拟对象 Mark 开（已落盘）</source>
            <translation>FVAS: product %1 virtual object Mark on (saved)</translation>
        </message>
        <message>
            <source>FVAS：品种 %1 虚拟对象 Mark 关（已落盘）</source>
            <translation>FVAS: product %1 virtual object Mark off (saved)</translation>
        </message>
        <message>
            <source>读产品尺寸失败：%1</source>
            <translation>Failed to read the product size: %1</translation>
        </message>
        <message>
            <source>FVPC：系统虚拟模式 %1，对象 %2、目标 %3%4</source>
            <translation>FVPC: system virtual mode %1, object %2, target %3%4</translation>
        </message>
        <message>
            <source>，产品尺寸 L1 %1 W1 %2 L2 %3 W2 %4</source>
            <translation>, product size L1 %1 W1 %2 L2 %3 W2 %4</translation>
        </message>
        <message>
            <source>对位工具重载：界面改了品种参数，按品种 %1 重新取虚拟对象使能与产品尺寸</source>
            <translation>Align tool reloaded: product parameters were changed in the UI; virtual object enable and product size re-read from product %1</translation>
        </message>
        <message>
            <source>虚拟对象 Mark 回放失败（%1）：位置数 %2（%3）求不出 Mark 坐标系或偏移表不够</source>
            <translation>Virtual object Mark replay failed (%1): with %2 positions (%3) the Mark coordinate system cannot be built or the offset table is too short</translation>
        </message>
        <message>
            <source>分离</source>
            <translation>separated</translation>
        </message>
        <message>
            <source>不分离</source>
            <translation>not separated</translation>
        </message>
        <message>
            <source>虚拟对象 Mark[%1]：(%2, %3) → (%4, %5)</source>
            <translation>Virtual object Mark[%1]: (%2, %3) → (%4, %5)</translation>
        </message>
        <message>
            <source>示教位置 %1 不在 1..%2</source>
            <translation>Teach position %1 is not in 1..%2</translation>
        </message>
        <message>
            <source>当前品种没有开启虚拟对象 Mark</source>
            <translation>The current product has not enabled the virtual object Mark</translation>
        </message>
        <message>
            <source>位置没有映射工位或虚拟对象定位节点</source>
            <translation>Position is not mapped to a workstation or a virtual object locating node</translation>
        </message>
        <message>
            <source>[位置%1]虚拟对象模板曝光表没有导入，不切曝光</source>
            <translation>[Position %1] virtual object template exposure table was not imported, exposure not switched</translation>
        </message>
        <message>
            <source>示教拍照等待时停止运行</source>
            <translation>Run stopped while waiting to snap for teaching</translation>
        </message>
        <message>
            <source>[位置%1]虚拟对象定位失败</source>
            <translation>[Position %1] virtual object locating failed</translation>
        </message>
        <message>
            <source>[位置%1]对象定位失败</source>
            <translation>[Position %1] object locating failed</translation>
        </message>
        <message>
            <source>[位置%1]示教%2：(%3, %4, %5)，轴位 (%6, %7, %8)</source>
            <translation>[Position %1] taught %2: (%3, %4, %5), axes (%6, %7, %8)</translation>
        </message>
        <message>
            <source>虚拟对象</source>
            <translation>virtual object</translation>
        </message>
        <message>
            <source>结果槽个数与位置数 %1 不一致</source>
            <translation>Result slot count does not match the position count %1</translation>
        </message>
        <message>
            <source>虚拟对象位置 %1 没有定位成功</source>
            <translation>Virtual object position %1 was not located successfully</translation>
        </message>
        <message>
            <source>虚拟对象与对象拍照时的 D 轴不一致（差超过 1e-6）</source>
            <translation>D axis differs between the virtual object and object snaps (difference over 1e-6)</translation>
        </message>
        <message>
            <source>对象位置 %1 换算平台坐标失败（%2）</source>
            <translation>Object position %1 failed to convert to platform coordinates (%2)</translation>
        </message>
        <message>
            <source>虚拟对象位置 %1 换算平台坐标失败（%2）</source>
            <translation>Virtual object position %1 failed to convert to platform coordinates (%2)</translation>
        </message>
        <message>
            <source>求虚拟对象偏移失败（%1）：只支持分离 4 位、不分离 2..6 位</source>
            <translation>Failed to compute the virtual object offsets (%1): only 4 separated or 2..6 non-separated positions are supported</translation>
        </message>
        <message>
            <source>虚拟对象偏移[%1]：(%2, %3)</source>
            <translation>Virtual object offset[%1]: (%2, %3)</translation>
        </message>
        <message>
            <source>对象各次拍照的 D 轴不一致（差超过 1e-6）</source>
            <translation>D axis differs between object snaps (difference over 1e-6)</translation>
        </message>
        <message>
            <source>手输虚拟对象偏移只支持不分离 2 位置</source>
            <translation>Manual virtual object offsets only support 2 non-separated positions</translation>
        </message>
        <message>
            <source>手输偏移个数 %1 与位置数 %2 不一致</source>
            <translation>Manual offset count %1 does not match the position count %2</translation>
        </message>
        <message>
            <source>存虚拟对象偏移：当前品种没开虚拟对象 Mark，什么都不改</source>
            <translation>Save virtual object offsets: the current product has not enabled the virtual object Mark, nothing changed</translation>
        </message>
        <message>
            <source>要存的偏移个数 %1 与位置数 %2 不一致</source>
            <translation>Offset count to save %1 does not match the position count %2</translation>
        </message>
        <message>
            <source>存虚拟对象偏移的扩展号 %1 不在 0..%2（扩展数）：一项都没写</source>
            <translation>Extension index %1 for saving virtual object offsets is outside 0..%2 (extension count): nothing was written</translation>
        </message>
        <message>
            <source>存虚拟对象偏移：品种 %1、扩展 %2，%3 项</source>
            <translation>Saved virtual object offsets: product %1, extension %2, %3 entries</translation>
        </message>
    </context>
    <context>
        <name>AlignJson</name>
        <message>
            <source>%1 应为数字</source>
            <translation>%1 should be a number</translation>
        </message>
        <message>
            <source>%1 不是有限数</source>
            <translation>%1 is not a finite number</translation>
        </message>
        <message>
            <source>%1 应为整数</source>
            <translation>%1 should be an integer</translation>
        </message>
        <message>
            <source>%1 超出范围 [%2, %3]：%4</source>
            <translation>%1 out of range [%2, %3]: %4</translation>
        </message>
        <message>
            <source>%1 应为布尔（true / false）</source>
            <translation>%1 should be a boolean (true / false)</translation>
        </message>
        <message>
            <source>%1 应为字符串</source>
            <translation>%1 should be a string</translation>
        </message>
        <message>
            <source>%1 应为对象</source>
            <translation>%1 should be an object</translation>
        </message>
        <message>
            <source>%1 应为数组</source>
            <translation>%1 should be an array</translation>
        </message>
        <message>
            <source>%1 应为 %2 个数的数组</source>
            <translation>%1 should be an array of %2 numbers</translation>
        </message>
    </context>
    <context>
        <name>AlignProduct</name>
        <message>
            <source>%1 应为 %2 组，当前 %3 组</source>
            <translation>%1 should have %2 groups, got %3</translation>
        </message>
        <message>
            <source>%1 应为 %2 个布尔的数组</source>
            <translation>%1 should be an array of %2 booleans</translation>
        </message>
        <message>
            <source>%1 应为布尔（true / false）</source>
            <translation>%1 should be a boolean (true / false)</translation>
        </message>
        <message>
            <source>%1 最多 %2 个位置，当前 %3</source>
            <translation>%1 allows at most %2 positions, got %3</translation>
        </message>
        <message>
            <source>%1 应为 %2 个模板槽的数组</source>
            <translation>%1 should be an array of %2 template slots</translation>
        </message>
        <message>
            <source>%1 缺 shutter 或 gain（品种级相机参数的必需项）</source>
            <translation>%1 is missing shutter or gain (required product camera parameters)</translation>
        </message>
        <message>
            <source>%1 启用了分区域补偿，但行 %2 × 列 %3 不在 1..25 内（行、列都至少 1）或区域尺寸不是有限数</source>
            <translation>%1 enables regional offset, but rows %2 × columns %3 is not within 1..25 (rows and columns at least 1) or the area size is not finite</translation>
        </message>
        <message>
            <source>%1 最多 %2 项，当前 %3 项</source>
            <translation>%1 allows at most %2 entries, currently %3</translation>
        </message>
        <message>
            <source>%1 不能为负</source>
            <translation>%1 cannot be negative</translation>
        </message>
        <message>
            <source>%1 应为字符串</source>
            <translation>%1 should be a string</translation>
        </message>
        <message>
            <source>%1 应有 1..%2 组，当前 %3 组</source>
            <translation>%1 should have 1..%2 groups, got %3</translation>
        </message>
        <message>
            <source>%1：相机号 %2 重复</source>
            <translation>%1: camera number %2 is duplicated</translation>
        </message>
        <message>
            <source>%1 应为 [0, %2) 的品种下标</source>
            <translation>%1 should be a product index in [0, %2)</translation>
        </message>
        <message>
            <source>%1 与 children 长度不一致</source>
            <translation>%1 length differs from children</translation>
        </message>
        <message>
            <source>AlignProductTable::fromJson：输出指针为空</source>
            <translation>AlignProductTable::fromJson: output pointer is null</translation>
        </message>
        <message>
            <source>products.json 的品种数 %1 超过上限 %2</source>
            <translation>products.json has %1 products, above the limit %2</translation>
        </message>
    </context>
    <context>
        <name>AlignSearch</name>
        <message>
            <source>%1 应为 %2 个辅助点，当前 %3 个</source>
            <translation>%1 should have %2 auxiliary points, got %3</translation>
        </message>
        <message>
            <source>%1 最多 %2 个槽，当前 %3 个</source>
            <translation>%1 allows at most %2 slots, got %3</translation>
        </message>
        <message>
            <source>%1 最多 %2 组，当前 %3 组</source>
            <translation>%1 allows at most %2 groups, got %3</translation>
        </message>
        <message>
            <source>AlignSearchData::fromJson：输出指针为空</source>
            <translation>AlignSearchData::fromJson: output pointer is null</translation>
        </message>
        <message>
            <source>SearchData 目标 %1 槽、对象 %2 槽，工位位置数是 %3</source>
            <translation>SearchData has %1 target slots and %2 object slots, but the station has %3 positions</translation>
        </message>
        <message>
            <source>SearchData 扩展槽 %1 目标 %2 槽、对象 %3 槽，工位位置数是 %4</source>
            <translation>SearchData extension slot %1 has %2 target slots and %3 object slots; the workstation position count is %4</translation>
        </message>
        <message>
            <source>SearchData 多目标槽 %1 有 %2 个目标槽，工位位置数是 %3</source>
            <translation>SearchData multi-target slot %1 has %2 target slots; the workstation position count is %3</translation>
        </message>
    </context>
    <context>
        <name>AsciiTemplate</name>
        <message>
            <source>ASCII 模板协议不支持字读写，请用发送结果节点</source>
            <translation>The ASCII template protocol does not support word read/write; use the Send Result node</translation>
        </message>
    </context>
    <context>
        <name>AsmBoardRows</name>
        <message>
            <source>来料预检</source>
            <translation>Incoming inspection</translation>
        </message>
        <message>
            <source>核心装配引导</source>
            <translation>Core assembly guidance</translation>
        </message>
        <message>
            <source>机构动作与安全互锁</source>
            <translation>Motion and safety interlock</translation>
        </message>
        <message>
            <source>贴后质检与自补偿</source>
            <translation>Post-placement inspection and self-compensation</translation>
        </message>
        <message>
            <source>点 %1 · %2</source>
            <translation>Point %1 · %2</translation>
        </message>
        <message>
            <source>%1  没找到</source>
            <translation>%1  not found</translation>
        </message>
        <message>
            <source>%1  (%2, %3)  %4°  分 %5</source>
            <translation>%1  (%2, %3)  %4°  score %5</translation>
        </message>
        <message>
            <source>卡槽：来料检测工具放这里（Q2 开放）</source>
            <translation>Slot: incoming inspection tools go here (opens in Q2)</translation>
        </message>
        <message>
            <source>目标轴位 A %1</source>
            <translation>Target axes A %1</translation>
        </message>
        <message>
            <source>产品偏差 P %1</source>
            <translation>Product deviation P %1</translation>
        </message>
        <message>
            <source>第 %1 轮  %2</source>
            <translation>Round %1  %2</translation>
        </message>
        <message>
            <source>残差 %1</source>
            <translation>Residual %1</translation>
        </message>
        <message>
            <source>本轮：%1（%2）</source>
            <translation>This run: %1 (%2)</translation>
        </message>
        <message>
            <source>没装配：启动一次或重装之后才能触发</source>
            <translation>Not assembled: start or rebuild once before triggering</translation>
        </message>
        <message>
            <source>开机后还没有动作</source>
            <translation>No action since startup</translation>
        </message>
        <message>
            <source>闭环 %1 次</source>
            <translation>%1 closed-loop round(s)</translation>
        </message>
        <message>
            <source>产品偏差</source>
            <translation>Product deviation</translation>
        </message>
        <message>
            <source>残差</source>
            <translation>Residual</translation>
        </message>
        <message>
            <source>没接上</source>
            <translation>Not connected</translation>
        </message>
        <message>
            <source>没装配</source>
            <translation>Not assembled</translation>
        </message>
        <message>
            <source>产线停着（先按顶栏「启动」）</source>
            <translation>Line stopped (press "Start" in the top bar first)</translation>
        </message>
        <message>
            <source>忙</source>
            <translation>Busy</translation>
        </message>
        <message>
            <source>空闲</source>
            <translation>Idle</translation>
        </message>
        <message>
            <source>没跑</source>
            <translation>Not run</translation>
        </message>
        <message>
            <source>被中止</source>
            <translation>Aborted</translation>
        </message>
        <message>
            <source>第 %1 轮 · %2</source>
            <translation>Round %1 · %2</translation>
        </message>
    </context>
    <context>
        <name>AsmCalibStore</name>
        <message>
            <source>位置「%1」的标定字段不全或类型不对</source>
            <translation>Calibration of position "%1" is incomplete or has wrong types</translation>
        </message>
        <message>
            <source>标定文件「%1」读不进来（%2），按没有标定起，原文件另存为 .bad</source>
            <translation>Cannot read calibration file "%1" (%2); starting without calibration, the original was saved as .bad</translation>
        </message>
        <message>
            <source>位置「%1」的标定有非有限数，拒绝落盘</source>
            <translation>Calibration of position "%1" has non-finite numbers; not saved</translation>
        </message>
    </context>
    <context>
        <name>AsmCompute</name>
        <message>
            <source>目标 %1 个、对象 %2 个，对不上（每个点要一个目标、一个对象）</source>
            <translation>%1 targets and %2 objects do not match (each point needs one target and one object)</translation>
        </message>
        <message>
            <source>点数 %1 超过 %2</source>
            <translation>Point count %1 exceeds %2</translation>
        </message>
        <message>
            <source>平台类型不是 XYD（其它构型在 Q4）</source>
            <translation>Platform type is not XYD (other kinematics come in Q4)</translation>
        </message>
        <message>
            <source>第 %1 个点的目标点号 %2 与对象点号 %3 对不上</source>
            <translation>Point %1: target point number %2 does not match object point number %3</translation>
        </message>
        <message>
            <source>拍照位置「%1」（点 %2）没有有效标定</source>
            <translation>Photo position "%1" (point %2) has no valid calibration</translation>
        </message>
        <message>
            <source>拍照位置「%1」（点 %2）没有定位成功的 Mark</source>
            <translation>Photo position "%1" (point %2) has no successfully located mark</translation>
        </message>
        <message>
            <source>补偿偏置只支持 2–5 个点（现在 %1 个点）</source>
            <translation>Compensation offsets support 2–5 points only (now %1 points)</translation>
        </message>
        <message>
            <source>拍照位置「%1」像素换平台失败（%2）</source>
            <translation>Photo position "%1": pixel to platform conversion failed (%2)</translation>
        </message>
        <message>
            <source>补偿失败（%1）</source>
            <translation>Compensation failed (%1)</translation>
        </message>
        <message>
            <source>目标轴修正失败（%1）</source>
            <translation>Target axis correction failed (%1)</translation>
        </message>
        <message>
            <source>求解失败（%1）</source>
            <translation>Solving failed (%1)</translation>
        </message>
        <message>
            <source>输出换算失败（%1）</source>
            <translation>Output conversion failed (%1)</translation>
        </message>
    </context>
    <context>
        <name>AsmPlcCodec</name>
        <message>
            <source>值 %1 放大 1000 倍后超出 32 位整数，写不进 PLC</source>
            <translation>Value %1 times 1000 exceeds a 32-bit integer and cannot be written to the PLC</translation>
        </message>
    </context>
    <context>
        <name>AsmPlcMotion</name>
        <message>
            <source>写 PLC 地址 %1 失败：%2</source>
            <translation>Writing PLC address %1 failed: %2</translation>
        </message>
        <message>
            <source>运动被中止</source>
            <translation>Motion aborted</translation>
        </message>
        <message>
            <source>读到位信号失败：%1</source>
            <translation>Reading the in-position signal failed: %1</translation>
        </message>
        <message>
            <source>等 PLC 到位信号超时（地址 %1 应为 %2）</source>
            <translation>Timed out waiting for the PLC in-position signal (address %1 should be %2)</translation>
        </message>
        <message>
            <source>PLC 运动输出没有接通信通道</source>
            <translation>PLC motion output has no communication channel</translation>
        </message>
        <message>
            <source>写运动目标失败：%1</source>
            <translation>Writing the motion target failed: %1</translation>
        </message>
        <message>
            <source>读当前轴位失败：%1</source>
            <translation>Reading the current axis position failed: %1</translation>
        </message>
    </context>
    <context>
        <name>AsmPlcPoller</name>
        <message>
            <source>PLC 命令字轮询已经在跑</source>
            <translation>PLC command polling is already running</translation>
        </message>
    </context>
    <context>
        <name>AsmRuntime</name>
        <message>
            <source>品种号 %1 越界（共 %2 个品种）</source>
            <translation>Product number %1 is out of range (%2 products)</translation>
        </message>
        <message>
            <source>等帧超时，这一轮没有跑</source>
            <translation>Timed out waiting for a frame; this cycle did not run</translation>
        </message>
    </context>
    <context>
        <name>AsmSceneRenderer</name>
        <message>
            <source>虚拟场景的相机「%1」定义不全（名字、文件夹、图幅、像素当量）</source>
            <translation>Virtual scene camera "%1" is incomplete (name, folder, image size, pixel scale)</translation>
        </message>
        <message>
            <source>虚拟场景的点 %1 用的相机「%2」不在场景里</source>
            <translation>Virtual scene point %1 uses camera "%2", which is not in the scene</translation>
        </message>
        <message>
            <source>虚拟场景至少要一台相机、一个点</source>
            <translation>The virtual scene needs at least one camera and one point</translation>
        </message>
        <message>
            <source>虚拟场景写图失败：%1</source>
            <translation>The virtual scene failed to write an image: %1</translation>
        </message>
        <message>
            <source>虚拟场景换图失败：%1</source>
            <translation>The virtual scene failed to replace an image: %1</translation>
        </message>
    </context>
    <context>
        <name>AsmSimStage</name>
        <message>
            <source>仿真平台 %1 ms 内没到位</source>
            <translation>Simulated stage did not reach position within %1 ms</translation>
        </message>
        <message>
            <source>运动被中止</source>
            <translation>Motion aborted</translation>
        </message>
    </context>
    <context>
        <name>AsmStageBoard</name>
        <message>
            <source>主干工步：锁定（结构由拍照位置表生成，只能改参数）</source>
            <translation>Trunk step: locked (the structure is generated from the capture position table; only parameters can be changed)</translation>
        </message>
    </context>
    <context>
        <name>AsmStepCore</name>
        <message>
            <source>拍照位置表里没有%1位置</source>
            <translation>The photo position table has no %1 position</translation>
        </message>
        <message>
            <source>装配工位没有接位置端口（没有经装配器装配）</source>
            <translation>The assembly station has no position port (it was not assembled)</translation>
        </message>
        <message>
            <source>读当前轴位失败：%1</source>
            <translation>Reading the current axis position failed: %1</translation>
        </message>
        <message>
            <source>%1没有定位成功</source>
            <translation>%1 not located</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>点 %1 缺%2位置</source>
            <translation>Point %1 has no %2 position</translation>
        </message>
    </context>
    <context>
        <name>AsmToolsAction</name>
        <message>
            <source>装配工位「%1」没有运行时（没有经装配器装配）</source>
            <translation>Assembly station "%1" has no runtime (it was not assembled)</translation>
        </message>
        <message>
            <source>本轮没有动作（动作号 %1），五段都不跑</source>
            <translation>No action this cycle (action %1); no section runs</translation>
        </message>
    </context>
    <context>
        <name>AsmToolsSteps</name>
        <message>
            <source>装配工位「%1」没有运行时（没有经装配器装配）</source>
            <translation>Assembly station "%1" has no runtime (it was not assembled)</translation>
        </message>
        <message>
            <source>装配工步只在装配工位的运行器里跑（编辑区试跑 / 单跑不执行）：用阶段板上的动作按钮</source>
            <translation>Assembly steps only run in the assembly station's runner (editor trial runs / single-node runs do not execute them): use the action buttons on the stage board</translation>
        </message>
        <message>
            <source>平台偏差 %1 超出限位，不下发</source>
            <translation>Platform deviation %1 exceeds the travel limits; not sent</translation>
        </message>
        <message>
            <source>装配工位没有运动输出，闭环对位动不了平台</source>
            <translation>The assembly station has no motion output; closed-loop alignment cannot move the stage</translation>
        </message>
        <message>
            <source>闭环对位被中止</source>
            <translation>Closed-loop alignment aborted</translation>
        </message>
        <message>
            <source>拍对象</source>
            <translation>Snap object</translation>
        </message>
        <message>
            <source>计算</source>
            <translation>Calculate</translation>
        </message>
        <message>
            <source>下发 %1 次仍没达标（偏差 %2）</source>
            <translation>Still out of precision after %1 moves (deviation %2)</translation>
        </message>
        <message>
            <source>下发并等到位</source>
            <translation>Move and wait in position</translation>
        </message>
        <message>
            <source>残差 %1 超出容差</source>
            <translation>Residual %1 is out of tolerance</translation>
        </message>
    </context>
    <context>
        <name>AsmTriggerHub</name>
        <message>
            <source>未知动作 %1</source>
            <translation>Unknown action %1</translation>
        </message>
        <message>
            <source>触发中枢没有接上装配工位</source>
            <translation>The trigger hub is not connected to an assembly station</translation>
        </message>
        <message>
            <source>装配工位「%1」正在执行上一个动作</source>
            <translation>Assembly station "%1" is still running the previous action</translation>
        </message>
        <message>
            <source>装配工位没接这一下：%1</source>
            <translation>The assembly station did not accept the trigger: %1</translation>
        </message>
        <message>
            <source>装配工位「%1」正在执行动作：跑完再换品种</source>
            <translation>Assembly station "%1" is executing an action: change the product after it finishes</translation>
        </message>
        <message>
            <source>本动作该跑的「%1」没跑（门或头节点被改过、停用？）：结果不可信，不回 OK</source>
            <translation>"%1", which this action must run, did not run (was a gate or the head node changed or disabled?): the result is not trustworthy, OK is not reported</translation>
        </message>
        <message>
            <source>「%1」没给出目标轴位：不回 OK（PLC 不能拿空轴位去走）</source>
            <translation>"%1" produced no target axis position: OK is not reported (the PLC must not move with an empty axis position)</translation>
        </message>
        <message>
            <source>「%1」没给出残差：不回 OK</source>
            <translation>"%1" produced no residual: OK is not reported</translation>
        </message>
        <message>
            <source>没有工位运行器</source>
            <translation>No station runner</translation>
        </message>
    </context>
    <context>
        <name>AsmTrunk</name>
        <message>
            <source>主干缺节点「%1」</source>
            <translation>Trunk is missing node "%1"</translation>
        </message>
        <message>
            <source>主干节点「%1」的类型是 %2，应当是 %3</source>
            <translation>Trunk node "%1" has type %2, expected %3</translation>
        </message>
        <message>
            <source>主干多出节点「%1」（主干锁定，不能加节点）</source>
            <translation>Trunk has an extra node "%1" (the trunk is locked; nodes cannot be added)</translation>
        </message>
        <message>
            <source>主干缺连线「%1」</source>
            <translation>Trunk is missing link "%1"</translation>
        </message>
        <message>
            <source>主干多出连线「%1」</source>
            <translation>Trunk has an extra link "%1"</translation>
        </message>
        <message>
            <source>主干连线有重复</source>
            <translation>Trunk has duplicate links</translation>
        </message>
        <message>
            <source>门「%1」的参数 %2 被改过</source>
            <translation>Gate "%1": parameter %2 was modified</translation>
        </message>
        <message>
            <source>主干节点「%1」被停用了（主干节点一律启用）</source>
            <translation>Trunk node "%1" is disabled (trunk nodes are always enabled)</translation>
        </message>
        <message>
            <source>拍照工步「%1」的用途被改过</source>
            <translation>Capture step "%1": role was modified</translation>
        </message>
        <message>
            <source>工位「%1」不在方案里</source>
            <translation>Station "%1" is not in the solution</translation>
        </message>
        <message>
            <source>没有方案</source>
            <translation>No recipe</translation>
        </message>
        <message>
            <source>方案里没有工位「%1」</source>
            <translation>The solution has no station "%1"</translation>
        </message>
        <message>
            <source>工位「%1」不是装配工位</source>
            <translation>Station "%1" is not an assembly station</translation>
        </message>
        <message>
            <source>拍照位置「%1」的相机「%2」不在方案里</source>
            <translation>Photo position "%1": camera "%2" is not in the solution</translation>
        </message>
        <message>
            <source>位置工位「%1」已是方案里的别的工位，不属于装配工位「%2」</source>
            <translation>Position station "%1" is another station in the solution and does not belong to assembly station "%2"</translation>
        </message>
    </context>
    <context>
        <name>AsmTypes</name>
        <message>
            <source>无</source>
            <translation>none</translation>
        </message>
        <message>
            <source>拍目标</source>
            <translation>Snap target</translation>
        </message>
        <message>
            <source>拍对象</source>
            <translation>Snap object</translation>
        </message>
        <message>
            <source>计算</source>
            <translation>Calculate</translation>
        </message>
        <message>
            <source>复检</source>
            <translation>Recheck</translation>
        </message>
        <message>
            <source>全流程</source>
            <translation>Full cycle</translation>
        </message>
        <message>
            <source>软触发</source>
            <translation>Software trigger</translation>
        </message>
        <message>
            <source>手动</source>
            <translation>Manual</translation>
        </message>
        <message>
            <source>PLC</source>
            <translation>PLC</translation>
        </message>
        <message>
            <source>IO</source>
            <translation>IO</translation>
        </message>
        <message>
            <source>机器人</source>
            <translation>Robot</translation>
        </message>
        <message>
            <source>无错误</source>
            <translation>No error</translation>
        </message>
        <message>
            <source>忙</source>
            <translation>Busy</translation>
        </message>
        <message>
            <source>未知命令</source>
            <translation>Unknown command</translation>
        </message>
        <message>
            <source>品种号越界</source>
            <translation>Product index out of range</translation>
        </message>
        <message>
            <source>拍照失败</source>
            <translation>Capture failed</translation>
        </message>
        <message>
            <source>没有标定</source>
            <translation>Not calibrated</translation>
        </message>
        <message>
            <source>缺目标或对象</source>
            <translation>Missing target or object</translation>
        </message>
        <message>
            <source>计算失败</source>
            <translation>Computation failed</translation>
        </message>
        <message>
            <source>超限</source>
            <translation>Out of travel limits</translation>
        </message>
        <message>
            <source>运动超时</source>
            <translation>Motion timeout</translation>
        </message>
        <message>
            <source>闭环未收敛</source>
            <translation>Closed loop did not converge</translation>
        </message>
        <message>
            <source>复检超差</source>
            <translation>Recheck out of tolerance</translation>
        </message>
        <message>
            <source>被中止</source>
            <translation>Aborted</translation>
        </message>
        <message>
            <source>配置错</source>
            <translation>Config error</translation>
        </message>
        <message>
            <source>目标</source>
            <translation>target</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
    </context>
    <context>
        <name>AsmVars</name>
        <message>
            <source>引擎变量「%1」不是有限数，拒绝落盘</source>
            <translation>Engine variable "%1" is not a finite number; not saved</translation>
        </message>
        <message>
            <source>引擎变量「%1」应当是数</source>
            <translation>Engine variable "%1" must be a number</translation>
        </message>
        <message>
            <source>引擎变量「%1」应当是 true / false</source>
            <translation>Engine variable "%1" must be true / false</translation>
        </message>
        <message>
            <source>引擎变量「%1」应当是对象</source>
            <translation>Engine variable "%1" must be an object</translation>
        </message>
        <message>
            <source>引擎变量「%1」应当是文字</source>
            <translation>Engine variable "%1" must be text</translation>
        </message>
        <message>
            <source>引擎变量「%1」的点号不合法</source>
            <translation>Engine variable "%1": invalid point number</translation>
        </message>
        <message>
            <source>写不了「%1」：%2</source>
            <translation>Cannot write "%1": %2</translation>
        </message>
        <message>
            <source>顶层不是对象</source>
            <translation>Top level is not an object</translation>
        </message>
        <message>
            <source>引擎变量文件「%1」读不进来（%2），按空变量起，原文件另存为 .bad</source>
            <translation>Cannot read engine variable file "%1" (%2); starting empty, the original was saved as .bad</translation>
        </message>
    </context>
    <context>
        <name>AssemblyAssembler</name>
        <message>
            <source>装配工位「%1」：%2</source>
            <translation>Assembly station "%1": %2</translation>
        </message>
        <message>
            <source>装配工位「%1」的虚拟场景：%2</source>
            <translation>Virtual scene of assembly station "%1": %2</translation>
        </message>
        <message>
            <source>装配工位「%1」写标定失败：%2</source>
            <translation>Assembly station "%1" failed to write its calibration: %2</translation>
        </message>
        <message>
            <source>装配工位「%1」的主干与拍照位置表不一致：%2（在装配页改一下拍照位置表即可重生成）</source>
            <translation>The trunk of assembly station "%1" does not match its position table: %2 (edit the position table on the assembly page to regenerate it)</translation>
        </message>
        <message>
            <source>装配工位「%1」没有运行器（不在本机执行？）</source>
            <translation>Assembly station "%1" has no runner (is it not run on this machine?)</translation>
        </message>
        <message>
            <source>装配工位「%1」的位置工位「%2」不在方案里</source>
            <translation>Position station "%2" of assembly station "%1" is not in the solution</translation>
        </message>
        <message>
            <source>位置工位「%1」要软触发、从相机取图</source>
            <translation>Position station "%1" must use a software trigger and take images from a camera</translation>
        </message>
        <message>
            <source>装配工位「%1」的运动输出通道「%2」不在方案里</source>
            <translation>Motion output channel "%2" of assembly station "%1" is not in the solution</translation>
        </message>
        <message>
            <source>装配工位「%1」的 PLC 命令字通道「%2」不在方案里</source>
            <translation>PLC command channel "%2" of assembly station "%1" is not in the solution</translation>
        </message>
        <message>
            <source>动作进行中，跑完再改拍照位置表</source>
            <translation>An action is running; edit the capture position table after it finishes</translation>
        </message>
        <message>
            <source>运行没重装成：%1</source>
            <translation>The runtime was not rebuilt: %1</translation>
        </message>
    </context>
    <context>
        <name>AssemblyDef</name>
        <message>
            <source>装配定义的「%1」应当是%2</source>
            <translation>Assembly definition field "%1" must be %2</translation>
        </message>
        <message>
            <source>整数</source>
            <translation>Integer</translation>
        </message>
        <message>
            <source>数</source>
            <translation>a number</translation>
        </message>
        <message>
            <source>true / false</source>
            <translation>true / false</translation>
        </message>
        <message>
            <source>文字</source>
            <translation>Text</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>%1 的用途「%2」不认识（target / object）</source>
            <translation>%1: unknown role "%2" (target / object)</translation>
        </message>
        <message>
            <source>%1 的安装方式「%2」不认识（fixed / follow）</source>
            <translation>%1: unknown mount "%2" (fixed / follow)</translation>
        </message>
        <message>
            <source>运动输出方式「%1」不认识（none / sim / plc）</source>
            <translation>Unknown motion output kind "%1" (none / sim / plc)</translation>
        </message>
        <message>
            <source>文字数组</source>
            <translation>an array of text</translation>
        </message>
        <message>
            <source>数组</source>
            <translation>an array</translation>
        </message>
        <message>
            <source>平台类型「%1」不认识（Q1 只支持 XYD，其它构型在 Q4）</source>
            <translation>Unknown platform type "%1" (Q1 supports XYD only; other kinematics come in Q4)</translation>
        </message>
        <message>
            <source>工艺模板「%1」不认识（Q1 只有引导贴装 guidePlace）</source>
            <translation>Unknown process template "%1" (Q1 only has guidePlace)</translation>
        </message>
        <message>
            <source>品种表不能为空</source>
            <translation>The product list must not be empty</translation>
        </message>
        <message>
            <source>第 %1 个品种名为空</source>
            <translation>Product %1 has an empty name</translation>
        </message>
        <message>
            <source>品种名「%1」重复</source>
            <translation>Duplicate product name "%1"</translation>
        </message>
        <message>
            <source>当前品种下标 %1 越界（共 %2 个品种）</source>
            <translation>Current product index %1 is out of range (%2 products)</translation>
        </message>
        <message>
            <source>拍照位置要有 1–16 个（现在 %1 个）</source>
            <translation>There must be 1–16 photo positions (currently %1)</translation>
        </message>
        <message>
            <source>第 %1 个拍照位置没有名字</source>
            <translation>Photo position %1 has no name</translation>
        </message>
        <message>
            <source>拍照位置名「%1」重复</source>
            <translation>Duplicate photo position name "%1"</translation>
        </message>
        <message>
            <source>拍照位置「%1」没有选相机</source>
            <translation>Photo position "%1" has no camera</translation>
        </message>
        <message>
            <source>拍照位置「%1」的点号 %2 越界（1–8）</source>
            <translation>Photo position "%1": point %2 is out of range (1–8)</translation>
        </message>
        <message>
            <source>拍照位置「%1」是随动安装：随动的换算放在 Q10，Q1 只支持固定安装</source>
            <translation>Photo position "%1" uses a moving mount: moving mounts come in Q10, Q1 supports fixed mounts only</translation>
        </message>
        <message>
            <source>拍照位置「%1」没有位置工位名</source>
            <translation>Photo position "%1" has no position station</translation>
        </message>
        <message>
            <source>位置工位「%1」被两个拍照位置共用</source>
            <translation>Position station "%1" is shared by two photo positions</translation>
        </message>
        <message>
            <source>拍照位置「%1」没有定位节点名</source>
            <translation>Photo position "%1" has no locating node</translation>
        </message>
        <message>
            <source>点 %1 有 %2 个%3位置（每个点要恰好一个目标位置、一个对象位置）</source>
            <translation>Point %1 has %2 %3 positions (each point needs exactly one target and one object position)</translation>
        </message>
        <message>
            <source>点 %1 缺%2位置（每个点要恰好一个目标位置、一个对象位置）</source>
            <translation>Point %1 has no %2 position (each point needs exactly one target and one object position)</translation>
        </message>
        <message>
            <source>平台轴向只能是 1 或 −1（现在 X=%1、Y=%2、D=%3）</source>
            <translation>Platform axis signs must be 1 or −1 (now X=%1, Y=%2, D=%3)</translation>
        </message>
        <message>
            <source>超限值必须是有限数</source>
            <translation>Travel limits must be finite numbers</translation>
        </message>
        <message>
            <source>超限的 %1 下限 %2 大于上限 %3</source>
            <translation>Travel limit %1: minimum %2 is greater than maximum %3</translation>
        </message>
        <message>
            <source>运动输出走 PLC 时要填通道名</source>
            <translation>PLC motion output needs a channel name</translation>
        </message>
        <message>
            <source>运动输出的基址 %1 不合法</source>
            <translation>Invalid motion output base address %1</translation>
        </message>
        <message>
            <source>等到位超时 %1 ms 不合法</source>
            <translation>Invalid in-position timeout %1 ms</translation>
        </message>
        <message>
            <source>仿真平台走到率 %1 不合法（0–1.5）</source>
            <translation>Invalid simulated stage gain %1 (0–1.5)</translation>
        </message>
        <message>
            <source>仿真平台运动耗时 %1 ms 不合法</source>
            <translation>Invalid simulated stage move time %1 ms</translation>
        </message>
        <message>
            <source>PLC 命令字触发开着却没填通道名</source>
            <translation>PLC command trigger is enabled but has no channel name</translation>
        </message>
        <message>
            <source>PLC 命令字触发的基址 %1 不合法</source>
            <translation>Invalid PLC command trigger base address %1</translation>
        </message>
        <message>
            <source>PLC 命令字触发的轮询周期 %1 ms 不合法（1–1000）</source>
            <translation>Invalid PLC command trigger poll period %1 ms (1–1000)</translation>
        </message>
        <message>
            <source>工位「%1」不是装配工位</source>
            <translation>Station "%1" is not an assembly station</translation>
        </message>
        <message>
            <source>工位「%1」不在方案里</source>
            <translation>Station "%1" is not in the solution</translation>
        </message>
        <message>
            <source>品种号 %1 越界（共 %2 个品种）</source>
            <translation>Product number %1 is out of range (%2 products)</translation>
        </message>
    </context>
    <context>
        <name>BarCodeParams</name>
        <message>
            <source>element_size_max=%1 小于 element_size_min=%2；请同时调高 elementSizeMax（缺省 8.0）</source>
            <translation>element_size_max=%1 is less than element_size_min=%2; raise elementSizeMax as well (default 8.0)</translation>
        </message>
        <message>
            <source>未知码制：%1</source>
            <translation>Unknown code type: %1</translation>
        </message>
        <message>
            <source>码文正则不合法：%1（位置 %2）</source>
            <translation>Invalid "Text regex": %1 (at position %2)</translation>
        </message>
    </context>
    <context>
        <name>BarCodeTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>BinarizeParams</name>
        <message>
            <source>灰度区间：下限（%1）必须小于上限（%2），否则一个前景像素都取不到</source>
            <translation>"Gray range": "Min gray level" (%1) must be less than "Max gray level" (%2), otherwise no pixel is taken as foreground</translation>
        </message>
    </context>
    <context>
        <name>BinarizeTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>BlobParams</name>
        <message>
            <source>掩码尺寸 maskSize=%1 须为奇数：mean_image / var_threshold 的掩码要有唯一的中心像素，偶数会让结果整体偏移半个像素</source>
            <translation>"Mask size" maskSize=%1 must be odd: the mean_image / var_threshold mask needs a unique center pixel; an even size shifts the whole result by half a pixel</translation>
        </message>
        <message>
            <source>各向异性上限 anisometryMax=%1 无效：该特征恒 ≥1，上限只能填 0（关闭本条筛选）或 ≥1</source>
            <translation>"Max anisometry" anisometryMax=%1 is invalid: this feature is always ≥ 1, so the limit can only be 0 (turns this filter off) or ≥ 1</translation>
        </message>
    </context>
    <context>
        <name>BlobTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>BvFineModel</name>
        <message>
            <source>精定位参数 %1.%2 不是有限数值</source>
            <translation>Fine-stage parameter %1.%2 is not a finite number</translation>
        </message>
        <message>
            <source>精定位参数 %1.%2 不是整数</source>
            <translation>Fine-stage parameter %1.%2 is not an integer</translation>
        </message>
        <message>
            <source>精定位参数 %1.%2 不是真假值</source>
            <translation>Fine-stage parameter %1.%2 is not a boolean</translation>
        </message>
        <message>
            <source>精定位参数 %1.%2 不是 JSON 对象</source>
            <translation>Fine-stage parameter %1.%2 is not a JSON object</translation>
        </message>
        <message>
            <source>精定位参数 %1.mask 不是 JSON 数组</source>
            <translation>Fine-stage parameter %1.mask is not a JSON array</translation>
        </message>
        <message>
            <source>精定位参数越界：%1 = %2，应在 [%3, %4]</source>
            <translation>Fine-stage parameter out of range: %1 = %2, expected [%3, %4]</translation>
        </message>
        <message>
            <source>精定位参数 fine.lines 应有 %1 条，给了 %2 条</source>
            <translation>Fine-stage parameter fine.lines must have %1 entries, got %2</translation>
        </message>
        <message>
            <source>精定位参数 %1：起点与终点重合</source>
            <translation>Fine-stage parameter %1: start and end points coincide</translation>
        </message>
        <message>
            <source>精定位参数越界：%1 = %2，应为 1 / 2 / 4</source>
            <translation>Fine-stage parameter out of range: %1 = %2, expected 1 / 2 / 4</translation>
        </message>
        <message>
            <source>精定位参数 %1.patternRect 太小：至少 4×4 像素</source>
            <translation>Fine-stage parameter %1.patternRect is too small: at least 4×4 pixels</translation>
        </message>
        <message>
            <source>精定位参数 %1.quickRect 太小：至少 4×4 像素</source>
            <translation>Fine-stage parameter %1.quickRect is too small: at least 4×4 pixels</translation>
        </message>
        <message>
            <source>精定位参数 fine.lines 不是 JSON 数组</source>
            <translation>Fine-stage parameter fine.lines is not a JSON array</translation>
        </message>
        <message>
            <source>精定位参数 %1 不是 JSON 对象</source>
            <translation>Fine-stage parameter %1 is not a JSON object</translation>
        </message>
        <message>
            <source>精定位参数越界：%1 = %2，应在 [0, 2]</source>
            <translation>Fine-stage parameter out of range: %1 = %2, expected [0, 2]</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>精定位参数 fine 不是 JSON 对象：%1</source>
            <translation>Fine-stage parameter fine is not a JSON object: %1</translation>
        </message>
        <message>
            <source>101 基础粗定位</source>
            <translation>101 Base Rough Search</translation>
        </message>
        <message>
            <source>102 基础线定位</source>
            <translation>102 Base Line Search</translation>
        </message>
        <message>
            <source>103 基础角定位</source>
            <translation>103 Base Corner Search</translation>
        </message>
        <message>
            <source>104 基础圆定位</source>
            <translation>104 Base Circle Search</translation>
        </message>
        <message>
            <source>105 基础矩形定位</source>
            <translation>105 Base Rect Search</translation>
        </message>
        <message>
            <source>302 基础角圆组合定位</source>
            <translation>302 Base Corner-Circle Search</translation>
        </message>
        <message>
            <source>模板 %1：%2</source>
            <translation>Template %1: %2</translation>
        </message>
        <message>
            <source>几何定位失败</source>
            <translation>Quick Search failed</translation>
        </message>
        <message>
            <source>几何训练未成功</source>
            <translation>Quick Train is NG</translation>
        </message>
        <message>
            <source>区域定位失败</source>
            <translation>Pattern Search failed</translation>
        </message>
        <message>
            <source>区域训练未成功</source>
            <translation>Pattern Train is NG</translation>
        </message>
        <message>
            <source>粗定位训练未成功</source>
            <translation>Rough Train is NG</translation>
        </message>
        <message>
            <source>求交点失败</source>
            <translation>Find the intersection of line failed</translation>
        </message>
        <message>
            <source>找线训练未成功</source>
            <translation>Line Train is NG</translation>
        </message>
        <message>
            <source>找圆%1失败</source>
            <translation>Find Circle%1 failed</translation>
        </message>
        <message>
            <source>找线%1失败</source>
            <translation>Find line%1 failed</translation>
        </message>
        <message>
            <source>两条线夹角超限</source>
            <translation>Two Line Corner Failed</translation>
        </message>
        <message>
            <source>检测工具训练未成功</source>
            <translation>Inspect Tool Train is NG</translation>
        </message>
        <message>
            <source>直方图计算失败</source>
            <translation>Histogram Error</translation>
        </message>
        <message>
            <source>亮度范围超限</source>
            <translation>Mean Range Error</translation>
        </message>
        <message>
            <source>均匀度范围超限</source>
            <translation>Stddev Range Error</translation>
        </message>
        <message>
            <source>其它错误</source>
            <translation>UnKnow Error</translation>
        </message>
        <message>
            <source>几何检查定位失败</source>
            <translation>Quick Check Search failed</translation>
        </message>
        <message>
            <source>几何检查训练未成功</source>
            <translation>Quick Check Train is NG</translation>
        </message>
        <message>
            <source>区域检查定位失败</source>
            <translation>Pattern Check Search failed</translation>
        </message>
        <message>
            <source>区域检查训练未成功</source>
            <translation>Pattern Check Train is NG</translation>
        </message>
        <message>
            <source>找圆训练未成功</source>
            <translation>Circle Train is NG</translation>
        </message>
        <message>
            <source>103 旧模板没有找线灰度管控键：按关闭导入（BV 读缺键时取到什么值未核实，06 §11-1）</source>
            <translation>103 legacy template has no line gray-judge keys: imported as disabled (the value BV reads for missing keys is unverified, 06 §11-1)</translation>
        </message>
        <message>
            <source>找线 %1 的局外点 %2 多于卡尺数 %3 − 2：照导，运行时最多剔到剩 2 点</source>
            <translation>Line %1 outlier count %2 exceeds caliper count %3 − 2: imported as is; at run time at most down to 2 points are removed</translation>
        </message>
        <message>
            <source>找圆的局外点 %1 多于卡尺数 %2 − 3：照导，运行时最多剔到剩 3 点</source>
            <translation>Circle outlier count %1 exceeds caliper count %2 − 3: imported as is; at run time at most down to 3 points are removed</translation>
        </message>
        <message>
            <source>103 的灰度参数缺 Para_00：BV 此时不读预处理三键，照 BV 按预处理关闭导入</source>
            <translation>103 gray parameters lack Para_00: BV then skips the three pre-filter keys; imported with pre-filter disabled, like BV</translation>
        </message>
        <message>
            <source>103 找线前预处理已开：Quartz 用正确的窗口最大 / 最小值（BV 每行前几列读未初始化数据，差异登记表 P2-4a），不写 VSLog 调试图</source>
            <translation>103 pre-filter before line finding is on: Quartz computes the correct window max / min (BV reads uninitialized data in the first columns of each row, deviation register P2-4a) and writes no VSLog debug image</translation>
        </message>
        <message>
            <source>104 半径检测开着但上下限都是 0：每次都判 NG（BV 同样，照导）</source>
            <translation>104 radius inspection is on but both limits are 0: every run is NG (same as BV, imported as is)</translation>
        </message>
        <message>
            <source>105 检查模板带掩模（MaskEnable1=1）暂不支持导入：Mask1.bmp 的取值语义待现场样例核实（QF-08）</source>
            <translation>105 check template with mask (MaskEnable1=1) cannot be imported yet: the value semantics of Mask1.bmp await a field sample (QF-08)</translation>
        </message>
        <message>
            <source>105 检查工具开着但检查方式是「无」：BV 每次都判检查失败（码 0），照导</source>
            <translation>105 check tool is on but its mode is "None": BV fails the check every time (code 0); imported as is</translation>
        </message>
        <message>
            <source>BV 配置值不合法：%1</source>
            <translation>Invalid BV configuration value: %1</translation>
        </message>
        <message>
            <source>%1 的卡尺找线 / 找圆按 Quartz 自写内核近似（卡尺布局、差分核、剔点算法闭源），须用现场图回归（S-TL-14）</source>
            <translation>%1 caliper line / circle finding is approximated by the Quartz kernel (caliper layout, difference kernel and outlier removal are closed source); regress with field images (S-TL-14)</translation>
        </message>
    </context>
    <context>
        <name>BvFineStage</name>
        <message>
            <source>精定位只收 8 / 16 位单通道图，这张是 %1</source>
            <translation>The fine stage accepts only 8 / 16-bit single-channel images; this one is %1</translation>
        </message>
        <message>
            <source>找线 %1：拟合点不足 2 个（%2 个卡尺出点）</source>
            <translation>Line %1: fewer than 2 fit points (%2 calipers found an edge)</translation>
        </message>
        <message>
            <source>找线 %1：没有参与拟合的点，取不到辅助点</source>
            <translation>Line %1: no point took part in the fit, the auxiliary point is unavailable</translation>
        </message>
        <message>
            <source>找圆：拟合点不足 3 个（%1 个卡尺出点）</source>
            <translation>Circle: fewer than 3 fit points (%1 calipers found an edge)</translation>
        </message>
        <message>
            <source>没有找线工具</source>
            <translation>No line tool</translation>
        </message>
        <message>
            <source>角定位要 2 条找线</source>
            <translation>Corner search needs 2 line tools</translation>
        </message>
        <message>
            <source>灰度检测框落在图外</source>
            <translation>The gray inspection box lies outside the image</translation>
        </message>
        <message>
            <source>亮度 %1 不在 [%2, %3]</source>
            <translation>Mean %1 is not within [%2, %3]</translation>
        </message>
        <message>
            <source>均匀度 %1 不在 [%2, %3]</source>
            <translation>Stddev %1 is not within [%2, %3]</translation>
        </message>
        <message>
            <source>两线夹角 %1° 与真值 %2° 相差不小于 %3°</source>
            <translation>Line angle %1° differs from the reference %2° by at least %3°</translation>
        </message>
        <message>
            <source>两条线平行，求不出交点</source>
            <translation>The two lines are parallel; no intersection</translation>
        </message>
        <message>
            <source>圆心偏移的坐标系 / 偏移方式组合不认识</source>
            <translation>Unknown coordinate / offset mode combination for the circle center offset</translation>
        </message>
        <message>
            <source>半径 %1 不在 [%2, %3]</source>
            <translation>Radius %1 is not within [%2, %3]</translation>
        </message>
        <message>
            <source>矩形定位要 4 条找线</source>
            <translation>Rect search needs 4 line tools</translation>
        </message>
        <message>
            <source>找线 %1：拟合点不足 2 个</source>
            <translation>Line %1: fewer than 2 fit points</translation>
        </message>
        <message>
            <source>直线 %1 与直线 %2 平行，求不出交点</source>
            <translation>Line %1 and line %2 are parallel; no intersection</translation>
        </message>
        <message>
            <source>输出模式 %1 不认识</source>
            <translation>Unknown output mode %1</translation>
        </message>
        <message>
            <source>角圆组合要 2 条找线</source>
            <translation>Corner-circle search needs 2 line tools</translation>
        </message>
        <message>
            <source>工具类型 %1 没有精定位段</source>
            <translation>Tool type %1 has no fine stage</translation>
        </message>
    </context>
    <context>
        <name>BvImageTransfer</name>
        <message>
            <source>图像旋转 / 镜像失败：%1</source>
            <translation>Image rotation / mirroring failed: %1</translation>
        </message>
        <message>
            <source>Bayer 去马赛克只收 8 位单通道图，这张是 %1</source>
            <translation>Bayer demosaicing accepts only 8-bit single-channel images; this one is %1</translation>
        </message>
        <message>
            <source>Bayer 去马赛克失败：%1</source>
            <translation>Bayer demosaicing failed: %1</translation>
        </message>
        <message>
            <source>形态学预处理失败：%1</source>
            <translation>Morphological preprocessing failed: %1</translation>
        </message>
        <message>
            <source>输入图读不出图幅：%1</source>
            <translation>Cannot read the size of the input image: %1</translation>
        </message>
    </context>
    <context>
        <name>BvImport</name>
        <message>
            <source>对换日志 %1 的 stamp「%2」不是合法的目录名</source>
            <translation>Swap journal %1: stamp "%2" is not a valid directory name</translation>
        </message>
        <message>
            <source>对换日志 %1 里的工位名「%2」不是合法的目录名</source>
            <translation>Swap journal %1: workstation name "%2" is not a valid directory name</translation>
        </message>
        <message>
            <source>新的对位数据目录 %1 挪不开（是否被占用？），旧数据仍在 %2</source>
            <translation>New alignment data directory %1 cannot be moved away (in use?); the old data is still in %2</translation>
        </message>
        <message>
            <source>新建的对位数据目录 %1 挪不开（是否被占用？）</source>
            <translation>Newly created alignment data directory %1 cannot be moved away (in use?)</translation>
        </message>
        <message>
            <source>旧数据还在 %1，没能改回 %2</source>
            <translation>The old data is still in %1 and could not be renamed back to %2</translation>
        </message>
        <message>
            <source>工位 %1「%2」：位置 %3、相机 %4%5；平台轴方向 X/Y/D = %6/%7/%8、D 轴%9；协议 %10（%11）、基址 %12、临时区 %13、%14；生效倍率 X/Y/D = %15/%16/%17（%18）</source>
            <translation>Workstation %1 "%2": %3 positions, %4 cameras%5; stage axis directions X/Y/D = %6/%7/%8, D axis %9; protocol %10 (%11), base %12, temp area %13, %14; effective exponents X/Y/D = %15/%16/%17 (%18)</translation>
        </message>
        <message>
            <source>、目标对象分离</source>
            <translation>, target/object cameras separated</translation>
        </message>
        <message>
            <source>直接驱动</source>
            <translation>direct drive</translation>
        </message>
        <message>
            <source>直线驱动（臂长 %1 mm）</source>
            <translation>linear drive (arm %1 mm)</translation>
        </message>
        <message>
            <source>无通道</source>
            <translation>no channel</translation>
        </message>
        <message>
            <source>双字</source>
            <translation>double word</translation>
        </message>
        <message>
            <source>单字</source>
            <translation>single word</translation>
        </message>
        <message>
            <source>UsePlatformComm=1，取工位值</source>
            <translation>UsePlatformComm=1, workstation values</translation>
        </message>
        <message>
            <source>UsePlatformComm=0，取 Config.xml 系统值</source>
            <translation>UsePlatformComm=0, Config.xml system values</translation>
        </message>
        <message>
            <source>工位 %1：品种 %2 个、标定 %3 份、SearchData %4 份，没有一一对应</source>
            <translation>Workstation %1: %2 products, %3 calibrations and %4 SearchData do not correspond one to one</translation>
        </message>
        <message>
            <source>工位 %1 品种表自检失败（BV 配置值越界）：%2</source>
            <translation>Workstation %1: product table self-check failed (BV config value out of range): %2</translation>
        </message>
        <message>
            <source>工位 %1 品种 %2 的标定自检失败（BV 配置值越界）：%3</source>
            <translation>Workstation %1 product %2: calibration self-check failed (BV config value out of range): %3</translation>
        </message>
        <message>
            <source>工位 %1 品种 %2 的 SearchData 自检失败：%3</source>
            <translation>Workstation %1 product %2: SearchData self-check failed: %3</translation>
        </message>
        <message>
            <source>BvConfigImporter::importDir：输出指针为空</source>
            <translation>BvConfigImporter::importDir: output pointer is null</translation>
        </message>
        <message>
            <source>BV 配置目录不存在：%1</source>
            <translation>BV config directory does not exist: %1</translation>
        </message>
        <message>
            <source>平台表里当前系统没有工位</source>
            <translation>The current system in the platform table has no workstation</translation>
        </message>
        <message>
            <source>当前系统有 %1 个工位，超过上限 %2（S-CFG-09）</source>
            <translation>The current system has %1 workstations, more than the limit %2 (S-CFG-09)</translation>
        </message>
        <message>
            <source>工位 %1 在 BV 里是同一共享通信组（ShareCommEnable=1），共用一条连接：导入成一条通道（与 BV 一致）</source>
            <translation>Workstations %1 are in the same shared communication group in BV (ShareCommEnable=1) and share one connection: imported as one channel (same as BV)</translation>
        </message>
        <message>
            <source>工位 %1 共用这条通道：BV 每个工位各开一条连接、并行收发，Quartz 同一 PLC 端点合为一条通道、事务串行（导入选项开了同端点合并；关掉即与 BV 一致）</source>
            <translation>Workstations %1 share this channel: BV opens one connection per workstation and exchanges in parallel; Quartz merges the same PLC endpoint into one channel with serialized transactions (the import option to merge identical endpoints is on; turn it off to match BV)</translation>
        </message>
        <message>
            <source>共享通信组 %1 里各工位的 PLC 端点配置不一致：BV 组内共用一条连接、用哪个工位的配置取决于启动顺序，P1 不映射</source>
            <translation>Shared communication group %1: the workstations' PLC endpoint settings differ. BV shares one connection within the group and whose settings apply depends on start-up order; not mapped in P1</translation>
        </message>
        <message>
            <source>有 %1 项暂不支持的功能，未导入（不静默忽略；确需预演迁移可选「仍然导入并标记」）：
%2</source>
            <translation>%1 feature(s) not supported yet; nothing imported (not silently ignored; to rehearse a migration choose "Import anyway and mark"):
%2</translation>
        </message>
        <message>
            <source>导入未落盘：%1</source>
            <translation>Import not committed: %1</translation>
        </message>
        <message>
            <source>导入未落盘：对位数据目录 %1 是符号链接或联接点，整套替换会破坏链接指向的目录；请改成实目录后再导入</source>
            <translation>Import not committed: alignment data directory %1 is a symbolic link or junction, and a full replacement would damage the directory it points to; change it to a real directory before importing</translation>
        </message>
        <message>
            <source>导入未落盘：对位数据文件 %1 是更新版本（格式 %2）的程序存的，本程序（格式 %3）不覆盖它；现有对位数据未改动</source>
            <translation>Import not committed: alignment data file %1 was saved by a newer program version (format %2); this program (format %3) will not overwrite it; existing alignment data unchanged</translation>
        </message>
        <message>
            <source>导入未落盘：对位数据目录建不了：%1</source>
            <translation>Import not committed: cannot create the alignment data directory: %1</translation>
        </message>
        <message>
            <source>导入未落盘：清不掉上次残留的导入临时目录（%1）；现有对位数据未改动</source>
            <translation>Import not committed: cannot clear the leftover import staging directory (%1); existing alignment data unchanged</translation>
        </message>
        <message>
            <source>导入未落盘：备份目录建不了：%1；现有对位数据未改动</source>
            <translation>Import not committed: cannot create the backup directory: %1; existing alignment data unchanged</translation>
        </message>
        <message>
            <source>导入未落盘：对换日志写不了（%1）；现有对位数据未改动</source>
            <translation>Import not committed: cannot write the swap journal (%1); existing alignment data unchanged</translation>
        </message>
        <message>
            <source>；回滚没有完成：%1。对换日志 %2 已保留，下次导入或启动恢复时会再回滚</source>
            <translation>; rollback did not finish: %1. Swap journal %2 is kept and the rollback will be retried by the next import or start-up recovery</translation>
        </message>
        <message>
            <source>；已整批回滚，现有对位数据未改动</source>
            <translation>; the whole batch was rolled back, existing alignment data unchanged</translation>
        </message>
        <message>
            <source>导入未落盘：对位数据目录 %1 改名失败（是否被别的程序占用？）</source>
            <translation>Import not committed: renaming alignment data directory %1 failed (is it in use by another program?)</translation>
        </message>
        <message>
            <source>导入未落盘：新的对位数据目录 %1 就位失败</source>
            <translation>Import not committed: the new alignment data directory %1 could not be put in place</translation>
        </message>
        <message>
            <source>导入已落盘，但对换日志 %1 删不掉也改不了：请手工删除它，否则下次导入或启动恢复会把这次的结果回滚</source>
            <translation>Import committed, but swap journal %1 can neither be deleted nor updated: delete it manually, otherwise the next import or start-up recovery will roll this result back</translation>
        </message>
        <message>
            <source>对换日志 %1 删不掉，已标成「已完成」，下次导入时清理</source>
            <translation>Swap journal %1 cannot be deleted; marked as "committed" and will be cleaned up on the next import</translation>
        </message>
        <message>
            <source>（QZ-14：只告警，请对照 PLC 程序核对）</source>
            <translation> (QZ-14: warning only, check against the PLC program)</translation>
        </message>
        <message>
            <source>位置数 %1（%2）没有对应的对位方式（只有每侧 1..5 个点的 1v1…5v5）</source>
            <translation>Position count %1 (%2) has no matching alignment method (only 1v1...5v5 with 1..5 points per side)</translation>
        </message>
        <message>
            <source>目标对象分离</source>
            <translation>target/object separated</translation>
        </message>
        <message>
            <source>不分离</source>
            <translation>not separated</translation>
        </message>
        <message>
            <source>导入结果自检失败（BV 配置值越界或组合不合法）：%1</source>
            <translation>Import result self-check failed (BV config value out of range or invalid combination): %1</translation>
        </message>
        <message>
            <source>上次 BV 导入的对换日志读不了（%1），无法自动回滚：请人工核对 %2 下各工位目录与 %3</source>
            <translation>The swap journal of the last BV import cannot be read (%1), automatic rollback impossible: please check the workstation directories under %2 and %3 manually</translation>
        </message>
        <message>
            <source>上次 BV 导入已完成，但对换日志 %1 删不掉，请手工删除</source>
            <translation>The last BV import completed, but swap journal %1 cannot be deleted; please delete it manually</translation>
        </message>
        <message>
            <source>上次 BV 导入在对换途中中断，回滚没有完成：%1（对换日志 %2 已保留）</source>
            <translation>The last BV import was interrupted while swapping and the rollback did not finish: %1 (swap journal %2 kept)</translation>
        </message>
        <message>
            <source>上次 BV 导入已回滚，但对换日志 %1 删不掉，请手工删除</source>
            <translation>The last BV import was rolled back, but swap journal %1 cannot be deleted; please delete it manually</translation>
        </message>
        <message>
            <source>上次 BV 导入在对换途中中断，已整批回滚为导入前的数据（%1）</source>
            <translation>The last BV import was interrupted while swapping; the whole batch was rolled back to the data from before the import (%1)</translation>
        </message>
        <message>
            <source>导入结果不完整：工位 %1 个、运行数据 %2 套</source>
            <translation>Import result is incomplete: %1 workstations, %2 data sets</translation>
        </message>
        <message>
            <source>导入未落盘：工位 %1 写临时目录失败（%2）；现有对位数据未改动</source>
            <translation>Import not written: workstation %1 failed to write the temp directory (%2); existing alignment data unchanged</translation>
        </message>
        <message>
            <source>取 0.0、不沿用上一槽（BV 每槽先清零或读进临时变量），请按 QF-07 对照 BV 核对</source>
            <translation>taken as 0.0, not carried over from the previous slot (BV zeroes it per slot or reads it into a temporary), please check against BV per QF-07</translation>
        </message>
        <message>
            <source>缺失，BV 显式取 0（传统模板标定），不沿用上一位置</source>
            <translation>missing; BV explicitly uses 0 (traditional template calibration), not carried over from the previous position</translation>
        </message>
        <message>
            <source>位置 %1 启用了畸变校正，暂不支持（S-CAL-13，P6）</source>
            <translation>Position %1 has distortion correction enabled; not supported yet (S-CAL-13, P6)</translation>
        </message>
        <message>
            <source>位置 %1 的标定方式 %2 不是模板标定，暂不支持（P6）</source>
            <translation>Calibration mode %2 of position %1 is not template calibration; not supported yet (P6)</translation>
        </message>
        <message>
            <source>步长（%1, %2, %3）或求精角 %4 在重新标定时会被拒绝（D-003 / QZ-04）；已有标定结果照用</source>
            <translation>Step (%1, %2, %3) or refine angle %4 will be rejected when recalibrating (D-003 / QZ-04); existing calibration results are kept</translation>
        </message>
        <message>
            <source>BV 缺键显式置 0，不沿用上一槽</source>
            <translation>BV explicitly sets 0 for a missing key, not carried over from the previous slot</translation>
        </message>
        <message>
            <source>%1 = %2 与平台表的相机安装方式 %3 不一致：BV 加载失败（S-CFG-15），不导入</source>
            <translation>%1 = %2 does not match camera mounting %3 in the platform table: BV fails to load (S-CFG-15), not imported</translation>
        </message>
        <message>
            <source>%1 = 3（ShareX）：BV 加载失败，不导入</source>
            <translation>%1 = 3 (ShareX): BV fails to load, not imported</translation>
        </message>
        <message>
            <source>读不了，图像尺寸按未知（%1）</source>
            <translation>Unreadable, image size treated as unknown (%1)</translation>
        </message>
        <message>
            <source>%1 不存在（BV 读不到标定总表会静默用缺省重建全部标定，X-15），不导入</source>
            <translation>%1 does not exist (BV silently rebuilds all calibrations with defaults when the calibration table is unreadable, X-15), not imported</translation>
        </message>
        <message>
            <source>%1：根元素是 %2，应为 JobCalibs</source>
            <translation>%1: root element is %2, expected JobCalibs</translation>
        </message>
        <message>
            <source>%1 = %2 与逻辑平台 XYD（0）不符：BV 加载失败，不导入</source>
            <translation>%1 = %2 does not match the logical stage XYD (0): BV fails to load, not imported</translation>
        </message>
        <message>
            <source>缺失：BV 不查找结果直接读当前元素，映射的品种未定义（X-96），这个小品种不建映射</source>
            <translation>Missing: BV reads the current element without checking the lookup, the mapped product is undefined (X-96); no mapping for this child product</translation>
        </message>
        <message>
            <source>%1：品种表为空却有小品种映射</source>
            <translation>%1: the product table is empty but child products are mapped</translation>
        </message>
        <message>
            <source>%1 不存在（JobCalibs.xml 列了这个方案；BV 会让整张标定表加载失败并静默重建，X-15），不导入</source>
            <translation>%1 does not exist (JobCalibs.xml lists this calibration; BV fails the whole calibration table and silently rebuilds it, X-15), not imported</translation>
        </message>
        <message>
            <source>%1：根元素是 %2，应为 JobCalibConfig</source>
            <translation>%1: root element is %2, expected JobCalibConfig</translation>
        </message>
        <message>
            <source>标定方式 %1 不是模板标定，暂不支持（P6）</source>
            <translation>Calibration mode %1 is not template calibration; not supported yet (P6)</translation>
        </message>
        <message>
            <source>全局靶标旋转中心位置已启用：原样保留，暂不执行（P6）</source>
            <translation>Global target rotation center position is enabled: kept as is, not executed yet (P6)</translation>
        </message>
        <message>
            <source>值 %1 不是 0..3，按 BV 改成 Auto（S-CAL-01）</source>
            <translation>Value %1 is not 0..3, changed to Auto as BV does (S-CAL-01)</translation>
        </message>
        <message>
            <source>沿用上一位置的值（X-97：BV 读标定参数时对象跨位置复用）</source>
            <translation>carried over from the previous position (X-97: BV reuses the calibration parameter object across positions)</translation>
        </message>
        <message>
            <source>沿用上一槽的值（X-97：BV 读标定结果时对象跨槽复用）</source>
            <translation>carried over from the previous slot (X-97: BV reuses the calibration result object across slots)</translation>
        </message>
        <message>
            <source>AOI 实时在线补偿（会改基础补偿，P5）</source>
            <translation>AOI online offset (changes the base offset, P5)</translation>
        </message>
        <message>
            <source>关联标定（P6）</source>
            <translation>Relevance calibration (P6)</translation>
        </message>
        <message>
            <source>焊接（FWEL / FSOL，P5）</source>
            <translation>Welding (FWEL / FSOL, P5)</translation>
        </message>
        <message>
            <source>折弯检测（FBPF / FVAL，P5）</source>
            <translation>Bend inspection (FBPF / FVAL, P5)</translation>
        </message>
        <message>
            <source>%1 不存在（Jobs.xml 列了这个品种；BV 会让整张品种表加载失败并静默重建，X-15），不导入</source>
            <translation>%1 does not exist (Jobs.xml lists this product; BV fails the whole product table and silently rebuilds it, X-15), not imported</translation>
        </message>
        <message>
            <source>%1：根元素是 %2，应为 JobConfig</source>
            <translation>%1: root element is %2, expected JobConfig</translation>
        </message>
        <message>
            <source>补偿坐标系 %1（对角 Mark）只在每侧 2 个点（2v2）时有定义，当前位置数 %2 不支持（X-03 / D-106）</source>
            <translation>Offset coordinate system %1 (diagonal Mark) is only defined with 2 points per side (2v2); the current position count %2 is not supported (X-03 / D-106)</translation>
        </message>
        <message>
            <source>八字对位已启用，但位置数 %1 的组合下 BV 取不到两 Mark 距离、每次对位都会失败（只认不分离 2 位 / 分离 4 位 / 分离 8 位）；照导</source>
            <translation>Eight-shape alignment is enabled, but with position count %1 BV cannot get the two-Mark distance and every alignment will fail (only non-separate 2 / separate 4 / separate 8 positions are accepted); imported as is</translation>
        </message>
        <message>
            <source>%1：分区域补偿已启用，但行 %2 × 列 %3 不在 1..25 内（行、列都至少 1，S-OFS-09），不导入</source>
            <translation>%1: regional offset is enabled, but rows %2 × columns %3 is not within 1..25 (rows and columns at least 1, S-OFS-09); not imported</translation>
        </message>
        <message>
            <source>虚拟对象 Mark 已启用，但平台选项 ShowVirtualObjectTemplate（显示虚拟对象模板）关着：BV 运行页一刷新就把当前品种内存里的虚拟对象使能改成 0、之后存品种落盘 0，对位按没开跑——Quartz 按这个稳态导成 0（差异登记表 D-175）；要用虚拟对象，导入后在对位窗口品种页打开</source>
            <translation>Virtual object Mark is enabled, but platform option ShowVirtualObjectTemplate (show virtual object template) is off: BV's run page clears the current product's virtual object enable to 0 on refresh, then saves 0 with the product and aligns as if it were off. Quartz imports this steady state as 0 (deviation register D-175); to use the virtual object, enable it on the Products page of the Alignment window after import</translation>
        </message>
        <message>
            <source>虚拟对象 Mark 已启用，但位置数 %1（%2）的组合 BV 求不出 Mark 坐标系、每次对位都失败（只认分离 4 位 / 不分离 2–6 位）；照导</source>
            <translation>Virtual object Mark is enabled, but with %1 positions (%2) BV cannot build the Mark coordinate system and every alignment fails (only 4 separated / 2–6 non-separated positions); imported as is</translation>
        </message>
        <message>
            <source>分离</source>
            <translation>separated</translation>
        </message>
        <message>
            <source>位置虚拟的品种标志开着，但平台选项 EnableTargetAndObjectPositionVirtualMode 关着：BV 不执行，原样保留</source>
            <translation>Position virtual product flags are on, but the platform option EnableTargetAndObjectPositionVirtualMode is off: BV does not apply them, kept as is</translation>
        </message>
        <message>
            <source>目标多标记点模式（P3+，未排期）</source>
            <translation>Target multi-mark mode (P3+, not scheduled)</translation>
        </message>
        <message>
            <source>对象多标记点模式（P3+，未排期）</source>
            <translation>Object multi-mark mode (P3+, not scheduled)</translation>
        </message>
        <message>
            <source>%1已启用，暂不支持</source>
            <translation>%1 is enabled; not supported yet</translation>
        </message>
        <message>
            <source>%1已启用：原样保留，暂不执行</source>
            <translation>%1 is enabled: kept as is, not executed yet</translation>
        </message>
        <message>
            <source>%1已启用（平台选项 %2 也开着，BV 会执行），暂不支持</source>
            <translation>%1 is enabled (platform option %2 is also on, BV executes it); not supported yet</translation>
        </message>
        <message>
            <source>%1的品种标志开着，但平台选项 %2 关着：BV 不执行，原样保留，暂不执行</source>
            <translation>The product flag of %1 is on, but platform option %2 is off: BV does not execute it; kept as is, not executed yet</translation>
        </message>
        <message>
            <source>根元素是 %1 不是 CamParam：BV 切这个品种时不改相机，照此导入为空</source>
            <translation>Root element is %1, not CamParam: BV does not change the camera when switching to this product; imported as empty</translation>
        </message>
        <message>
            <source>缺 Shutter 或 Gain：BV 切品种时从这台相机起都不改，照此只导入前 %1 台</source>
            <translation>Shutter or Gain missing: BV changes no camera from this one on when switching products; only the first %1 cameras imported</translation>
        </message>
        <message>
            <source>读不了，按空缓存（%1）</source>
            <translation>Unreadable, treated as an empty cache (%1)</translation>
        </message>
        <message>
            <source>根元素是 %1 不是 SearchData，按空缓存</source>
            <translation>Root element is %1, not SearchData; treated as an empty cache</translation>
        </message>
        <message>
            <source>%1 不存在（BV 读不到品种表会静默用缺省重建全部品种，X-15），不导入</source>
            <translation>%1 does not exist (BV silently rebuilds all products with defaults when the product table is unreadable, X-15), not imported</translation>
        </message>
        <message>
            <source>%1：根元素是 %2，应为 Jobs</source>
            <translation>%1: root element is %2, expected Jobs</translation>
        </message>
        <message>
            <source>%1 = %2 与逻辑平台 XYD（0）不符：BV 加载失败（S-CFG-14），不导入</source>
            <translation>%1 = %2 does not match the logical stage XYD (0): BV fails to load (S-CFG-14), not imported</translation>
        </message>
        <message>
            <source>品种 %1 被多个小品种映射，名字取第一个</source>
            <translation>Product %1 is mapped by several child products; the first name is used</translation>
        </message>
        <message>
            <source>不是 Pos&lt;k&gt;_M&lt;j&gt; 形式的模板目录，跳过</source>
            <translation>Not a template directory of the form Pos&lt;k&gt;_M&lt;j&gt;, skipped</translation>
        </message>
        <message>
            <source>位置 %1 / 候补 %2 超出位置数 %3 或候补上限 4，跳过</source>
            <translation>Position %1 / candidate %2 exceeds position count %3 or candidate limit 4, skipped</translation>
        </message>
        <message>
            <source>没有 Model.bmp：这个模板 P1-5 无法重训</source>
            <translation>No Model.bmp: this template cannot be retrained in P1-5</translation>
        </message>
        <message>
            <source>读不了（%1），工具类型未知</source>
            <translation>Unreadable (%1), tool type unknown</translation>
        </message>
        <message>
            <source>不存在，工具类型未知</source>
            <translation>Does not exist, tool type unknown</translation>
        </message>
        <message>
            <source>没有可用的 ToolType，工具类型未知</source>
            <translation>No usable ToolType, tool type unknown</translation>
        </message>
        <message>
            <source>品种 %1 个、标定方案 %2 个，数量不等（S-CFG-16）：按品种号对齐，缺的标定按未标定，多的不导入；不补齐品种数</source>
            <translation>%1 products and %2 calibrations, counts differ (S-CFG-16): aligned by product number, missing calibrations treated as uncalibrated, extra ones not imported; product count not padded</translation>
        </message>
        <message>
            <source>当前品种 %1 与当前标定 %2 不同号：Quartz 只存一处当前号，取品种的（S-CFG-16）</source>
            <translation>Current product %1 and current calibration %2 differ: Quartz keeps one current index and uses the product's (S-CFG-16)</translation>
        </message>
        <message>
            <source>标定方案 %1..%2 没有对应品种，不导入</source>
            <translation>Calibrations %1..%2 have no matching product, not imported</translation>
        </message>
        <message>
            <source>大小品种模式：品种 %1 个少于应有的 %2 个，导入不补齐</source>
            <translation>Parent/child product mode: %1 products is fewer than the expected %2, not padded on import</translation>
        </message>
        <message>
            <source>品种与标定数量不等，按 BV 不补齐到 %1 个</source>
            <translation>Product and calibration counts differ, not padded to %1 as in BV</translation>
        </message>
        <message>
            <source>按 nMaxFAJobNums 补齐 %1 个缺省品种与未标定方案（%2..%3，S-CFG-08：只补不删）</source>
            <translation>Padded %1 default products and uncalibrated calibrations by nMaxFAJobNums (%2..%3, S-CFG-08: only add, never remove)</translation>
        </message>
        <message>
            <source>品种 %1 个（当前 %2）、标定方案 %3 份（已标定 %4 份）、有搜索结果缓存的品种 %5 个</source>
            <translation>%1 products (current %2), %3 calibrations (%4 calibrated), %5 products with a cached search result</translation>
        </message>
        <message>
            <source>导入了什么</source>
            <translation>Imported</translation>
        </message>
        <message>
            <source>缺键取缺省（与 BV 同口径）</source>
            <translation>Missing keys defaulted (same as BV)</translation>
        </message>
        <message>
            <source>假缺省（BV 实际值未定义，请对照 BV 核对）</source>
            <translation>Pseudo defaults (actual BV value undefined, check against BV)</translation>
        </message>
        <message>
            <source>已原样保留、暂不执行</source>
            <translation>Kept as is, not executed yet</translation>
        </message>
        <message>
            <source>暂不支持</source>
            <translation>Not supported yet</translation>
        </message>
        <message>
            <source>告警（请核对）</source>
            <translation>Warnings (please check)</translation>
        </message>
        <message>
            <source>BV 平台表组合约束不满足（S-CFG-09）：%1 位置数 %2 少于相机数 %3</source>
            <translation>BV platform table combination constraint violated (S-CFG-09): %1 position count %2 is less than camera count %3</translation>
        </message>
        <message>
            <source>BV 平台表组合约束不满足（S-CFG-09）：%1 目标 / 对象分离时要求相机数 ≥ 2、位置数为 4、6、…、16，当前相机 %2、位置 %3</source>
            <translation>BV platform table combination constraint violated (S-CFG-09): %1 separated target/object cameras need at least 2 cameras and 4, 6, ..., 16 positions; now %2 cameras, %3 positions</translation>
        </message>
        <message>
            <source>BV 平台表组合约束不满足（S-CFG-09）：%1 目标 / 对象不分离时位置数不能超过 8，当前 %2</source>
            <translation>BV platform table combination constraint violated (S-CFG-09): %1 without target/object separation the position count may not exceed 8; now %2</translation>
        </message>
        <message>
            <source>BV 平台表组合约束不满足（S-CFG-09）：%1 启用多标定扩展时扩展数应为 1..3，当前 %2</source>
            <translation>BV platform table combination constraint violated (S-CFG-09): %1 multi-calibration extension enabled needs an extension count of 1..3; now %2</translation>
        </message>
        <message>
            <source>拾取工位（P3）</source>
            <translation>Pick workstation (P3)</translation>
        </message>
        <message>
            <source>点胶工位（P4）</source>
            <translation>Glue workstation (P4)</translation>
        </message>
        <message>
            <source>第二通信口（P7）</source>
            <translation>Second communication port (P7)</translation>
        </message>
        <message>
            <source>联得定制通信流程（P7）</source>
            <translation>Liande custom communication flow (P7)</translation>
        </message>
        <message>
            <source>目标端在另一台电脑</source>
            <translation>Target side on another computer</translation>
        </message>
        <message>
            <source>对象端在另一台电脑</source>
            <translation>Object side on another computer</translation>
        </message>
        <message>
            <source>%1已启用：BV 运行时不读这个开关（只界面层的分机靶标标定用），原值照导；分机靶标标定的发送 / 获取按钮归 P2-5 / P3</source>
            <translation>%1 enabled: BV does not read this switch at run time (only the remote-machine target calibration UI uses it); the original value is imported as is; the send / fetch buttons of remote-machine target calibration belong to P2-5 / P3</translation>
        </message>
        <message>
            <source>中间平台类型 %1 不是 XYD，Quartz 现只支持 XYD（P6）</source>
            <translation>Intermediate platform type %1 is not XYD; Quartz currently supports only XYD (P6)</translation>
        </message>
        <message>
            <source>相机安装方式 %1 不是独立固定，Quartz 现只支持独立固定（P6）</source>
            <translation>Camera mounting %1 is not independent fixed; Quartz currently supports only independent fixed (P6)</translation>
        </message>
        <message>
            <source>大小品种已启用：品种表与大品种照导，按 nMaxFAJobNums × MaxChildJobNums 补齐不在导入时做</source>
            <translation>Parent/child products enabled: product table and parent products imported as is; padding by nMaxFAJobNums x MaxChildJobNums is not done on import</translation>
        </message>
        <message>
            <source>%1 下没有 Config.xml，不是 BetterVision 的 VSConfig 目录</source>
            <translation>There is no Config.xml under %1, not a BetterVision VSConfig directory</translation>
        </message>
        <message>
            <source>%1：根元素是 %2，应为 Config</source>
            <translation>%1: root element is %2, expected Config</translation>
        </message>
        <message>
            <source>CheckModeOnly 键存在，按 BV 一律视为真（C-10）：引擎做尺寸复核时强制检查模式与目标 / 对象距离检查（S-IN-04）；注意现场阈值若是 200 mm 之类的大值，复核形同虚设，迁移时宜收紧并重新示教（QU-08）</source>
            <translation>CheckModeOnly key present: treated as true like BV (C-10). The engine forces check mode and target / object distance checks when size-checking (S-IN-04); note that a large on-site threshold such as 200 mm makes the check meaningless — tighten it and re-teach during migration (QU-08)</translation>
        </message>
        <message>
            <source>CheckModeOnly 缺失，按 BV 视为假；注意 BV 首次启动补写 Config.xml 时会写成 1，下次启动即为真</source>
            <translation>CheckModeOnly missing, treated as false as in BV; note BV writes 1 when it rewrites Config.xml on first start, so it is true from the next start</translation>
        </message>
        <message>
            <source>管理员口令哈希 Code / Code2 不导入（QU-09：沿用 Quartz 用户体系）</source>
            <translation>Administrator password hashes Code / Code2 not imported (QU-09: Quartz user system is used)</translation>
        </message>
        <message>
            <source>CurSystemIndex = %1 超出系统数 %2，按 BV 改用系统 0</source>
            <translation>CurSystemIndex = %1 exceeds the system count %2, system 0 used as in BV</translation>
        </message>
        <message>
            <source>平台表有 %1 个系统，只导入当前系统 %2（Q-08）</source>
            <translation>The platform table has %1 systems, only the current system %2 is imported (Q-08)</translation>
        </message>
        <message>
            <source>根元素不是 UserCustomSet 或缺 SystemNum，BV 不用它；改用默认平台表</source>
            <translation>Root element is not UserCustomSet or SystemNum is missing, BV does not use it; the default platform table is used</translation>
        </message>
        <message>
            <source>没有可用的 UserCustomPlatformInfo.xml，平台表取 DefaultPlatformInfo.xml（= BV 内置 M2 定制表，07 §4.5）</source>
            <translation>No usable UserCustomPlatformInfo.xml, platform table taken from DefaultPlatformInfo.xml (= BV built-in M2 table, 07 4.5)</translation>
        </message>
        <message>
            <source>没有平台表文件，按 BV 内置 M2 定制表：1 个工位 XYD、相机 1、位置 2、目标随平台（07 §4.5）</source>
            <translation>No platform table file, BV built-in M2 table used: 1 workstation XYD, 1 camera, 2 positions, target moves with stage (07 4.5)</translation>
        </message>
        <message>
            <source>贴合轴（P6）</source>
            <translation>Fit axis (P6)</translation>
        </message>
        <message>
            <source>拾取按上料对位（P3）</source>
            <translation>Align by loading for pick (P3)</translation>
        </message>
        <message>
            <source>CIM 数据上传（P7）</source>
            <translation>CIM data upload (P7)</translation>
        </message>
        <message>
            <source>分离相机像素映射（P6）</source>
            <translation>Pixel mapping for separated cameras (P6)</translation>
        </message>
        <message>
            <source>实时在线补偿总开关（P5）</source>
            <translation>Online offset master switch (P5)</translation>
        </message>
        <message>
            <source>FVAL 对位中在线抓图（P5）</source>
            <translation>Online grab during FVAL alignment (P5)</translation>
        </message>
        <message>
            <source>折弯坐标传递（P5）</source>
            <translation>Bend coordinate transfer (P5)</translation>
        </message>
        <message>
            <source>XY+D 平台多位置拍照（P6）</source>
            <translation>XY+D stage multi-position snapshots (P6)</translation>
        </message>
        <message>
            <source>目标角度多次对位（XYPD，P6）</source>
            <translation>Target angle multiple alignment (XYPD, P6)</translation>
        </message>
        <message>
            <source>畸变校正与关联时存图（P6）</source>
            <translation>Save images for distortion correction and relevance (P6)</translation>
        </message>
        <message>
            <source>BV 配置值越界：%1 = %2（平台轴方向只认 1 / -1；2 = 不动只用于相机轴与贴合轴，BV 会把它当 +1）</source>
            <translation>BV config value out of range: %1 = %2 (stage axis directions only accept 1 / -1; 2 = not moving is only for camera and fit axes, BV treats it as +1)</translation>
        </message>
        <message>
            <source>PlatType = %1 被 BV 忽略（逻辑平台恒为 XYD，C-17）</source>
            <translation>PlatType = %1 is ignored by BV (the logical stage is always XYD, C-17)</translation>
        </message>
        <message>
            <source>%1 的值「%2」不是 IPv4 地址（a.b.c.d）</source>
            <translation>The value "%2" of %1 is not an IPv4 address (a.b.c.d)</translation>
        </message>
        <message>
            <source>PLC 协议号 %1 不在 P1 范围（只支持 62 / 65 基恩士上位链路、34 / 36 / 64 MC 3E 二进制）</source>
            <translation>PLC protocol %1 is not in P1 (only 62 / 65 Keyence host link and 34 / 36 / 64 MC 3E binary)</translation>
        </message>
        <message>
            <source>协议 62 是串口协议，通信类型却是 %1（应为 0 串口）</source>
            <translation>Protocol 62 is a serial protocol but the communication type is %1 (should be 0 serial)</translation>
        </message>
        <message>
            <source>协议 %1 是网口协议，通信类型却是 %2（应为 1 网口）</source>
            <translation>Protocol %1 is an Ethernet protocol but the communication type is %2 (should be 1 Ethernet)</translation>
        </message>
        <message>
            <source>对位一次发送多个结果（拾取多结果，P3）</source>
            <translation>Send multiple alignment results at once (pick multi-result, P3)</translation>
        </message>
        <message>
            <source>目标虚拟坐标系（YD / XD 平台像素映射，P6）</source>
            <translation>Target virtual coordinate system (YD / XD platform pixel mapping, P6)</translation>
        </message>
        <message>
            <source>同时标定多个位置（标定扩展，P6）</source>
            <translation>Calibrate several positions at once (calibration extension, P6)</translation>
        </message>
        <message>
            <source>拍照记录相机固定点（P3+，未排期）</source>
            <translation>Record camera fixed point while grabbing (P3+, not scheduled)</translation>
        </message>
        <message>
            <source>多标记点模式界面（P3+，未排期）</source>
            <translation>Multi-mark mode UI (P3+, not scheduled)</translation>
        </message>
        <message>
            <source>移动轴拍照验证标定（标定扩展，P6）</source>
            <translation>Verify calibration by moving axes (calibration extension, P6)</translation>
        </message>
        <message>
            <source>对象尺寸验证标定（标定扩展，P6）</source>
            <translation>Verify calibration by object size (calibration extension, P6)</translation>
        </message>
        <message>
            <source>目标尺寸验证关联（关联标定，P6）</source>
            <translation>Verify association by target size (association calibration, P6)</translation>
        </message>
        <message>
            <source>目标固定对位验证标定（标定扩展，P6）</source>
            <translation>Verify calibration by fixed-target alignment (calibration extension, P6)</translation>
        </message>
        <message>
            <source>CIM 数据上传已启用，暂不支持（P7）</source>
            <translation>CIM data upload is enabled; not supported yet (P7)</translation>
        </message>
        <message>
            <source>网口套接字类型 %1 不是客户端（1）：视觉当服务端或类型未知，暂不支持</source>
            <translation>Socket type %1 is not client (1): vision as server or unknown type; not supported yet</translation>
        </message>
        <message>
            <source>协议 %1 的寄存器区序号 %2（ZF / ZR 区）暂不支持（R-008）</source>
            <translation>Register area index %2 of protocol %1 (ZF / ZR area) not supported yet (R-008)</translation>
        </message>
        <message>
            <source>串口校验 %1（标记 / 空格校验）暂不支持</source>
            <translation>Serial parity %1 (mark / space parity) not supported yet</translation>
        </message>
        <message>
            <source>PLC 地址是 0.0.0.0（缺失或未配置），BV 同样连不上，请在通道里改成实际地址</source>
            <translation>The PLC address is 0.0.0.0 (missing or not configured); BV cannot connect either, change it to the real address in the channel</translation>
        </message>
        <message>
            <source>通信结束符「%1」不认识，按 CR</source>
            <translation>Unknown communication terminator "%1", CR used</translation>
        </message>
        <message>
            <source>单次读写上限 %1 超过基恩士上位链路的 %2 字，通道按 %2</source>
            <translation>Read/write limit %1 exceeds the %2 words of the Keyence host link; the channel uses %2</translation>
        </message>
        <message>
            <source>补偿上限为负（%1）：BV 界面允许这样存，但 FOFS 判定 |值| &gt; 上限恒成立，FOFS 恒回失败；照 BV 原值导入，请核对是否误填</source>
            <translation>Offset limit is negative (%1): the BV UI allows saving this, but FOFS checks |value| &gt; limit which always holds, so FOFS always replies failure; imported with the BV value, please check whether it was entered by mistake</translation>
        </message>
        <message>
            <source>BV 配置值越界：%1 的防撞上限 %2 必须大于下限 %3</source>
            <translation>BV config value out of range: anti-collision upper limit %2 of %1 must be greater than lower limit %3</translation>
        </message>
        <message>
            <source>MoveLimitJudgeMode = 1（UVWR 管控）：BV 恒判不超限（X-50），照抄，防撞形同关闭</source>
            <translation>MoveLimitJudgeMode = 1 (UVWR control): BV never reports an overrun (X-50); copied as is, anti-collision is effectively off</translation>
        </message>
        <message>
            <source>分区域补偿设置按钮开关已启用：BV 里它只控制对位信息页「分区域补偿设置」按钮显不显示，运行期分区域补偿只看品种的分区域补偿开关（Quartz 同此执行）；原样保留</source>
            <translation>Area-offset settings button switch is enabled: in BV it only shows or hides the "Area offset settings" button on the alignment info page; at runtime area offset only looks at the product's area-offset switch (Quartz does the same); kept as is</translation>
        </message>
        <message>
            <source>%1 不存在（平台表里有这个工位；BV 此时会弹框问是否新建缺省工位配置），不导入</source>
            <translation>%1 does not exist (the platform table has this workstation; BV would ask whether to create a default workstation config), not imported</translation>
        </message>
        <message>
            <source>%1：根元素是 %2，应为 WorkStationConfig</source>
            <translation>%1: root element is %2, expected WorkStationConfig</translation>
        </message>
        <message>
            <source>沿用上一位置的相机号（BV 读 PosInfo 时 posInfo 跨位置复用）</source>
            <translation>carried over the camera index from the previous position (BV reuses posInfo across positions when reading PosInfo)</translation>
        </message>
        <message>
            <source>缺 %1：沿用上一位置的值（BV 读 CamDisp 时 imageROI 跨位置复用），已补进 bvCamDisp</source>
            <translation>%1 missing: carried over from the previous position (BV reuses imageROI across positions when reading CamDisp), filled into bvCamDisp</translation>
        </message>
        <message>
            <source>生效的发送延时 %1 ms：P1 未实现发送前延时（R-008）</source>
            <translation>Effective send delay %1 ms: send delay is not implemented in P1 (R-008)</translation>
        </message>
        <message>
            <source>跨工位对象区（RWObj，%1 DM%2）已启用：原样保留，暂不执行（P5 FVAL）</source>
            <translation>Cross-workstation object area (RWObj, %1 DM%2) is enabled: kept as is, not executed yet (P5 FVAL)</translation>
        </message>
        <message>
            <source>读相机轴已启用：原样保留，暂不执行（P6）</source>
            <translation>Read camera axis is enabled: kept as is, not executed yet (P6)</translation>
        </message>
        <message>
            <source>二维码数据区已配置：原样保留，暂不执行（P5 读码）</source>
            <translation>QR code data area is configured: kept as is, not executed yet (P5 code reading)</translation>
        </message>
        <message>
            <source>写</source>
            <translation>write</translation>
        </message>
        <message>
            <source>读</source>
            <translation>read</translation>
        </message>
        <message>
            <source>位置虚拟总开关开着，但工位不是目标对象分离：BV 对位分派没有对应情形、每次对位都失败（02 §2.5.1），照导</source>
            <translation>Position virtual master switch is on, but the workstation is not target/object separated: BV alignment dispatch has no matching case and every alignment fails (02 §2.5.1); imported as is</translation>
        </message>
        <message>
            <source>位置虚拟总开关开着，但工位是分离 %1 位（只支持分离 8 位）：品种开了位置虚拟时对位回失败；Quartz 在这里把位置虚拟两侧都按没开（拍照、已拍好、闭环拍对象、FAFO 求取都按普通口径，标定后不做虚拟位置拷贝），BV 则会用对象模板拍目标相机、把对象标定拷到目标标定槽，照导</source>
            <translation>Position virtual master switch is on, but the workstation is separated with %1 positions (only separated 8 positions are supported): alignment fails when a product enables position virtual; Quartz treats position virtual as off on both sides here (snapping, already-snapped check, closed-loop object snapping and FAFO computation follow the normal rules, no virtual position copy after calibration), whereas BV snaps target cameras with the object template and copies object calibration into target calibration slots; imported as is</translation>
        </message>
        <message>
            <source>权限树不导入（QU-09：沿用 Quartz 用户体系）</source>
            <translation>Permission tree not imported (QU-09: Quartz user system is used)</translation>
        </message>
        <message>
            <source>XML 嵌套超过 %1 层（第 %2 行）</source>
            <translation>XML nesting exceeds %1 levels (line %2)</translation>
        </message>
        <message>
            <source>XML 格式错误：%1（第 %2 行第 %3 列）</source>
            <translation>XML format error: %1 (line %2, column %3)</translation>
        </message>
        <message>
            <source>XML 里没有根元素</source>
            <translation>No root element in the XML</translation>
        </message>
        <message>
            <source>%1：打不开（%2）</source>
            <translation>%1: cannot open (%2)</translation>
        </message>
        <message>
            <source>%1：文件过大（%2 字节），不是 BV 配置</source>
            <translation>%1: file too large (%2 bytes), not a BV config</translation>
        </message>
        <message>
            <source>同名元素出现 %1 次，取第一个（BV 取哪一个未定，Q-01）</source>
            <translation>Element appears %1 times, the first one is used (which one BV uses is undefined, Q-01)</translation>
        </message>
        <message>
            <source>%1 缺失（BV 必需键：缺了 BV 整份加载失败并静默重建，Quartz 不导入）</source>
            <translation>%1 missing (BV required key: without it BV fails the whole file and silently rebuilds it; Quartz does not import)</translation>
        </message>
        <message>
            <source>缺失，取缺省 %1</source>
            <translation>Missing, default %1 used</translation>
        </message>
        <message>
            <source>缺失，取 BV 先赋的缺省 %1；BV 随后无条件读当前元素，实际值未定义（X-96 / Q-01），请对照 BV 核对</source>
            <translation>Missing, the default %1 that BV assigns first is used; BV then unconditionally reads the current element, so the actual value is undefined (X-96 / Q-01); check against BV</translation>
        </message>
        <message>
            <source>%1 应为一个值，却含子元素</source>
            <translation>%1 should be a value but contains child elements</translation>
        </message>
        <message>
            <source>%1 的值「%2」不是整数</source>
            <translation>The value "%2" of %1 is not an integer</translation>
        </message>
        <message>
            <source>BV 配置值越界：%1 = %2（允许 %3 .. %4）</source>
            <translation>BV config value out of range: %1 = %2 (allowed %3 .. %4)</translation>
        </message>
        <message>
            <source>%1 的值「%2」不是有限数</source>
            <translation>The value "%2" of %1 is not a finite number</translation>
        </message>
    </context>
    <context>
        <name>BvRoughImage</name>
        <message>
            <source>彩色转灰只收 3 / 4 通道图，这张是 %1 通道</source>
            <translation>Color-to-gray accepts only 3- or 4-channel images; this one has %1 channels</translation>
        </message>
        <message>
            <source>彩色转灰只收 8 位彩色图，这张是 %1</source>
            <translation>Color-to-gray accepts only 8-bit color images; this one is %1</translation>
        </message>
        <message>
            <source>彩色转灰失败：%1</source>
            <translation>Color-to-gray failed: %1</translation>
        </message>
        <message>
            <source>软件 Gamma 只对 8 位图，这张是 %1</source>
            <translation>Software gamma only works on 8-bit images; this one is %1</translation>
        </message>
        <message>
            <source>软件 Gamma 失败：%1</source>
            <translation>Software gamma failed: %1</translation>
        </message>
    </context>
    <context>
        <name>BvRoughLocateParams</name>
        <message>
            <source>候补 1–4 不是 JSON 数组：%1</source>
            <translation>Candidates 1-4 is not a JSON array: %1</translation>
        </message>
        <message>
            <source>候补 1–4 最多 4 项，给了 %1 项</source>
            <translation>Candidates 1-4 holds at most 4 entries; got %1</translation>
        </message>
        <message>
            <source>候补 %1 既不是对象也不是 null</source>
            <translation>Candidate %1 is neither an object nor null</translation>
        </message>
        <message>
            <source>候补 %1：%2</source>
            <translation>Candidate %1: %2</translation>
        </message>
        <message>
            <source>候补 1–4 不是 JSON 数组</source>
            <translation>Candidates 1–4 is not a JSON array</translation>
        </message>
        <message>
            <source>品种模板不是 JSON 对象：%1</source>
            <translation>Product templates is not a JSON object: %1</translation>
        </message>
        <message>
            <source>品种模板的键「%1」不是 0..%2 的品种下标</source>
            <translation>Product templates key "%1" is not a product index in 0..%2</translation>
        </message>
        <message>
            <source>品种 %1 的模板集不是 JSON 对象</source>
            <translation>The template set of product %1 is not a JSON object</translation>
        </message>
        <message>
            <source>品种 %1：%2</source>
            <translation>Product %1: %2</translation>
        </message>
    </context>
    <context>
        <name>BvRoughLocateTool</name>
        <message>
            <source>训练图转灰失败：%1</source>
            <translation>Converting the training image to gray failed: %1</translation>
        </message>
        <message>
            <source>区域训练框落在训练图外（或被掩模全部挡掉）</source>
            <translation>The region training box lies outside the training image (or is fully masked)</translation>
        </message>
        <message>
            <source>几何训练框落在训练图外（或被掩模全部挡掉）</source>
            <translation>The geometry training box lies outside the training image (or is fully masked)</translation>
        </message>
        <message>
            <source>检查模板训练失败：%1</source>
            <translation>Check template training failed: %1</translation>
        </message>
        <message>
            <source>品种 %1 的候补 %2 没有配置</source>
            <translation>Candidate %2 of product %1 is not configured</translation>
        </message>
        <message>
            <source>品种 %1 的模板 %2 没有训练图（refImage 为空）</source>
            <translation>Template %2 of product %1 has no training image (refImage is empty)</translation>
        </message>
        <message>
            <source>品种 %1 的模板 %2 训练失败：%3</source>
            <translation>Template %2 of product %1 failed to train: %3</translation>
        </message>
        <message>
            <source>训练计数递增了但训练图为空，无法训练</source>
            <translation>Train count was incremented but the training image is empty; cannot train</translation>
        </message>
        <message>
            <source>候补 %1 没有配置</source>
            <translation>Candidate %1 is not configured</translation>
        </message>
        <message>
            <source>没有训练图（refImage 为空）</source>
            <translation>No training image (refImage is empty)</translation>
        </message>
        <message>
            <source>训练品种 %1 的模板 %2</source>
            <translation>training product %1 template %2</translation>
        </message>
        <message>
            <source>训练顶层模板 %1</source>
            <translation>training top-level template %1</translation>
        </message>
        <message>
            <source>超时（%1 ms）：%2 用完了这一帧的时间，模型已缓存，下一帧直接用</source>
            <translation>Timeout (%1 ms): %2 used up this frame's time; the model is cached and will be used from the next frame</translation>
        </message>
        <message>
            <source>模板 %1 训练失败：%2</source>
            <translation>Training template %1 failed: %2</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>品种 %1 没有模板（「品种模板」里没有下标 %2）</source>
            <translation>Product %1 has no template (index %2 is not in "Product templates")</translation>
        </message>
        <message>
            <source>模板 %1：%2</source>
            <translation>Template %1: %2</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>检查工具开着但检查方式是「无」</source>
            <translation>The check tool is on but its mode is "None"</translation>
        </message>
        <message>
            <source>检查模板没有训练</source>
            <translation>The check template is not trained</translation>
        </message>
        <message>
            <source>检查模板：%1</source>
            <translation>Check template: %1</translation>
        </message>
        <message>
            <source>已急停</source>
            <translation>Emergency stop</translation>
        </message>
        <message>
            <source>节拍预算已用完</source>
            <translation>Cycle-time budget exhausted</translation>
        </message>
        <message>
            <source>候补区间 [%1, %2] 里没有可试的模板（候补没启用或没配置）</source>
            <translation>No usable template in candidate range [%1, %2] (candidates disabled or not configured)</translation>
        </message>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>输入图像素类型 %1 与训练图 %2 不同</source>
            <translation>Input image pixel type %1 differs from the training image (%2)</translation>
        </message>
        <message>
            <source>超时（%1 ms）</source>
            <translation>Timed out (%1 ms)</translation>
        </message>
        <message>
            <source>没找到</source>
            <translation>Not found</translation>
        </message>
        <message>
            <source>候选全部被清晰度复核剔除（%1 个）</source>
            <translation>All candidates were rejected by the sharpness check (%1)</translation>
        </message>
    </context>
    <context>
        <name>BvRoughModel</name>
        <message>
            <source>几何工具定位失败</source>
            <translation>Quick Tool Search failed</translation>
        </message>
        <message>
            <source>几何工具训练未成功</source>
            <translation>Quick Tool Train is NG</translation>
        </message>
        <message>
            <source>区域工具定位失败</source>
            <translation>Pattern Tool Search failed</translation>
        </message>
        <message>
            <source>区域工具训练未成功</source>
            <translation>Pattern Tool Train is NG</translation>
        </message>
        <message>
            <source>固定位置工具定位失败</source>
            <translation>Fix Tool Search failed</translation>
        </message>
        <message>
            <source>固定位置工具训练未成功</source>
            <translation>Fix Tool Train is NG</translation>
        </message>
        <message>
            <source>粗定位方式认不出：%1</source>
            <translation>Unknown rough-locate mode: %1</translation>
        </message>
        <message>
            <source>彩色转灰通道认不出：%1</source>
            <translation>Unknown color-to-gray channel: %1</translation>
        </message>
        <message>
            <source>区域精度认不出：%1</source>
            <translation>Unknown region accuracy: %1</translation>
        </message>
        <message>
            <source>工具类型认不出：%1（只收 101 / 102 / 103 / 104 / 105 / 302）</source>
            <translation>Unknown tool type: %1 (only 101 / 102 / 103 / 104 / 105 / 302)</translation>
        </message>
        <message>
            <source>训练角下限 %1° 大于上限 %2°</source>
            <translation>Training angle low %1° is greater than high %2°</translation>
        </message>
        <message>
            <source>搜索角下限 %1° 大于上限 %2°</source>
            <translation>Search angle low %1° is greater than high %2°</translation>
        </message>
        <message>
            <source>缩放下限 %1 大于上限 %2</source>
            <translation>Scale low %1 is greater than high %2</translation>
        </message>
        <message>
            <source>区域训练框太小（%1×%2）：至少 4×4 像素</source>
            <translation>Region training box too small (%1×%2): at least 4×4 pixels</translation>
        </message>
        <message>
            <source>几何训练框太小（%1×%2）：至少 4×4 像素</source>
            <translation>Geometry training box too small (%1×%2): at least 4×4 pixels</translation>
        </message>
        <message>
            <source>Model.xml 语法错（第 %1 行）：%2</source>
            <translation>Model.xml syntax error (line %1): %2</translation>
        </message>
        <message>
            <source>Model.xml 没有根元素</source>
            <translation>Model.xml has no root element</translation>
        </message>
        <message>
            <source>缺键 %1/%2</source>
            <translation>Missing key %1/%2</translation>
        </message>
        <message>
            <source>%1/%2 不是有限数值：「%3」</source>
            <translation>%1/%2 is not a finite number: "%3"</translation>
        </message>
        <message>
            <source>%1/%2 不是整数：「%3」</source>
            <translation>%1/%2 is not an integer: "%3"</translation>
        </message>
        <message>
            <source>BV 配置值越界：%1 = %2，应在 [%3, %4]</source>
            <translation>BV config value out of range: %1 = %2, expected [%3, %4]</translation>
        </message>
        <message>
            <source>Model.xml 的根元素是「%1」，应为 Config</source>
            <translation>The root element of Model.xml is "%1"; expected Config</translation>
        </message>
        <message>
            <source>不支持的工具类型 107（二次粗定位，BV 里是死代码，QZ-05 拒绝加载）</source>
            <translation>Unsupported tool type 107 (second rough locate is dead code in BV; rejected per QZ-05)</translation>
        </message>
        <message>
            <source>不支持的工具类型 %1：BV 粗定位节点复刻 101 / 102 / 103 / 104 / 105 / 302，301 / 106 / 201 / 202 / 401 / 501 / 502 属 P3 以后</source>
            <translation>Unsupported tool type %1: the BV rough search node replicates 101 / 102 / 103 / 104 / 105 / 302; 301 / 106 / 201 / 202 / 401 / 501 / 502 come in P3 or later</translation>
        </message>
        <message>
            <source>BV 配置值越界：%1 = %2，应为 1 / 2 / 4</source>
            <translation>BV config value out of range: %1 = %2, expected 1 / 2 / 4</translation>
        </message>
        <message>
            <source>BV 配置值越界：训练角 AngleLow %1 &gt; AngleHigh %2</source>
            <translation>BV config value out of range: training AngleLow %1 &gt; AngleHigh %2</translation>
        </message>
        <message>
            <source>BV 配置值越界：搜索角 AngleLow %1 &gt; AngleHigh %2</source>
            <translation>BV config value out of range: search AngleLow %1 &gt; AngleHigh %2</translation>
        </message>
        <message>
            <source>BV 配置值越界：缩放 SizeLow %1 &gt; SizeHigh %2</source>
            <translation>BV config value out of range: SizeLow %1 &gt; SizeHigh %2</translation>
        </message>
        <message>
            <source>掩模模板（MaskEnable=1）暂不支持导入：Mask.bmp 的取值语义待现场样例核实（QF-08）</source>
            <translation>Masked templates (MaskEnable=1) cannot be imported yet: the value semantics of Mask.bmp await field samples (QF-08)</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>界面参考点 / 第二点与训练结果不一致（拖过点没重训）：按 BV 运行态取训练结果的值</source>
            <translation>The GUI model point / second point differs from the training result (moved without retraining): using the training result, as BV does at run time</translation>
        </message>
        <message>
            <source>几何定位按 HALCON 形状模型近似实现（Grau / NoiseThre / LengthThre 近似映射），须用现场图回归（S-TL-14）</source>
            <translation>Geometry locating is approximated with a HALCON shape model (Grau / NoiseThre / LengthThre mapped approximately); regress on field images (S-TL-14)</translation>
        </message>
        <message>
            <source>几何训练框斜切 %1 rad 按 0 近似</source>
            <translation>Geometry training box skew %1 rad is approximated as 0</translation>
        </message>
        <message>
            <source>区域旋转对称周期 %1：按结果角折叠近似（HALCON 无对应项）</source>
            <translation>Region rotational symmetry %1: approximated by folding the result angle (no HALCON counterpart)</translation>
        </message>
        <message>
            <source>清晰度复核已开：Quartz 自写清晰度量（Sobel 均值），比值阈值 %1 须按现场图重标（QZ-10）</source>
            <translation>Sharpness check is on: Quartz uses its own sharpness measure (mean Sobel); recalibrate ratio threshold %1 on field images (QZ-10)</translation>
        </message>
        <message>
            <source>模板目录不存在：%1</source>
            <translation>Template directory does not exist: %1</translation>
        </message>
        <message>
            <source>读不了 Model.xml：%1</source>
            <translation>Cannot read Model.xml: %1</translation>
        </message>
        <message>
            <source>缺 Model.bmp：%1</source>
            <translation>Missing Model.bmp: %1</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>105 检查工具开着而缺 %1（BV 加载此模板会失败）：%2</source>
            <translation>105 check tool is enabled but %1 is missing (BV fails to load this template): %2</translation>
        </message>
        <message>
            <source>Model.pts / Model.ptq 不导入，由 Model.bmp 在 HALCON 重训</source>
            <translation>Model.pts / Model.ptq are not imported; retrained in HALCON from Model.bmp</translation>
        </message>
    </context>
    <context>
        <name>CalcRules</name>
        <message>
            <source>规则不是合法的 JSON：%1（第 %2 个字符附近）</source>
            <translation>The rules are not valid JSON: %1 (near character %2)</translation>
        </message>
        <message>
            <source>规则要写成 JSON 数组：[ {"name": …, "expr": …}, … ]</source>
            <translation>The rules must be a JSON array: [ {"name": …, "expr": …}, … ]</translation>
        </message>
        <message>
            <source>第 %1 条规则</source>
            <translation>Rule %1</translation>
        </message>
        <message>
            <source>要写成 {"name": …, "expr": …}</source>
            <translation>Must be written as {"name": …, "expr": …}</translation>
        </message>
        <message>
            <source>%1要写成 {"name": …, "expr": …}</source>
            <translation>%1: must be written as {"name": …, "expr": …}</translation>
        </message>
        <message>
            <source>缺名字（name）</source>
            <translation>Missing name (name)</translation>
        </message>
        <message>
            <source>名字「%1」与前面的重复</source>
            <translation>The name "%1" is already used by an earlier rule</translation>
        </message>
        <message>
            <source>级别只认 NG / Warn（写的是「%1」）</source>
            <translation>Level must be NG or Warn (got "%1")</translation>
        </message>
        <message>
            <source>下限（min）要是数</source>
            <translation>Lower limit (min) must be a number</translation>
        </message>
        <message>
            <source>上限（max）要是数</source>
            <translation>Upper limit (max) must be a number</translation>
        </message>
        <message>
            <source>下限 %1 大于上限 %2</source>
            <translation>Lower limit %1 is greater than upper limit %2</translation>
        </message>
        <message>
            <source>缺表达式（expr）</source>
            <translation>Missing expression (expr)</translation>
        </message>
        <message>
            <source>表达式%1</source>
            <translation>Expression at %1</translation>
        </message>
        <message>
            <source>%1%2：%3</source>
            <translation>%1 %2: %3</translation>
        </message>
        <message>
            <source>「%1」</source>
            <translation>"%1"</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>CalcTool</name>
        <message>
            <source>「%1」：%2</source>
            <translation>"%1": %2</translation>
        </message>
        <message>
            <source>「%1」的结果要是数或真假（算出来的是文字）</source>
            <translation>The result of "%1" must be a number or true/false (it evaluated to text)</translation>
        </message>
        <message>
            <source>规则引用的节点这一件都不适用（条件没放行），没有可判的项</source>
            <translation>None of the nodes the rules reference apply to this part (the condition did not let it through), so there is nothing to judge</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>CalibCodedBoard</name>
        <message>
            <source>格距必须是正数，收到 %1 mm</source>
            <translation>The cell pitch must be positive; got %1 mm</translation>
        </message>
        <message>
            <source>只解出 %1 个码（至少要 2 个才定得出板的姿态）：检查码是否在视野内、是否过曝或离焦</source>
            <translation>Only %1 codes decoded (at least 2 are needed to fix the board pose): check that the codes are in the field of view and not overexposed or out of focus</translation>
        </message>
        <message>
            <source>%1 个码拟不出板的姿态（多半是码全挤在一条线上）</source>
            <translation>Cannot fit the board pose from %1 codes (most likely all the codes lie on one line)</translation>
        </message>
        <message>
            <source>只找到 %1 个角点：图可能离焦、过曝，或者根本不是棋盘格</source>
            <translation>Only %1 corners found: the image may be out of focus or overexposed, or it is not a chessboard at all</translation>
        </message>
        <message>
            <source>%1 个角点没有一个落在格点上：码与棋盘格对不上，多半是格距填错了（现填 %2 mm）</source>
            <translation>None of the %1 corners falls on a grid point: the codes do not match the chessboard; most likely the cell pitch is wrong (currently %2 mm)</translation>
        </message>
        <message>
            <source>把网格加密一倍能多收出 %1 个格点（%2 → %3）：说明填写的格距 %4 mm 比真实格距至少大了一倍。码内容里带了单位，这个错会让每个读数都偏半格而毫无提示——把格距改成 %5 mm 再试</source>
            <translation>Halving the grid spacing picks up %1 more grid points (%2 → %3): the entered cell pitch of %4 mm is at least twice the real pitch. The code content carries units, so this error would shift every reading by half a cell without any warning — change the cell pitch to %5 mm and try again</translation>
        </message>
        <message>
            <source>把网格放粗一倍仍能收到 %1 个格点（整格 %2 个）：说明填写的格距 %3 mm 比真实格距至少小了一倍。这个错不会让读数偏，但会把噪声当成格点收进来——把格距改成 %4 mm 再试</source>
            <translation>Doubling the grid spacing still picks up %1 grid points (%2 at full spacing): the entered cell pitch of %3 mm is at most half the real pitch. This error does not bias the readings, but it takes noise in as grid points — change the cell pitch to %4 mm and try again</translation>
        </message>
        <message>
            <source>解出 %1 个码、%2 个角点（原始 %3 个），实测格距 %4 px，模块窗口第 %5 档，吸附残差 RMS %6 µm</source>
            <translation>Decoded %1 codes and %2 corners (%3 raw), measured cell pitch %4 px, module-size window %5, snap residual RMS %6 µm</translation>
        </message>
        <message>
            <source>；格距自检 整格 %1 / 半格 %2 / 双格 %3</source>
            <translation>; pitch self-check: full %1 / half %2 / double %3</translation>
        </message>
        <message>
            <source>编码板检测失败：%1</source>
            <translation>Coded board detection failed: %1</translation>
        </message>
    </context>
    <context>
        <name>CalibPointSession</name>
        <message>
            <source>手输</source>
            <translation>manual entry</translation>
        </message>
        <message>
            <source>上游节点</source>
            <translation>the upstream node</translation>
        </message>
        <message>
            <source>通信读回</source>
            <translation>communication readback</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
        <message>
            <source>点号 %1 超出范围（共 %2 个点）</source>
            <translation>Point index %1 is out of range (%2 points in total)</translation>
        </message>
        <message>
            <source>第 %1 个点含非有限数</source>
            <translation>Point %1 contains a non-finite number</translation>
        </message>
        <message>
            <source>内部错误：输出为空</source>
            <translation>Internal error: the output is null</translation>
        </message>
        <message>
            <source>%1点标定还差 %2 个点（已采 %3 个，至少要 %4 个）</source>
            <translation>The %1 N-point calibration still needs %2 more points (%3 collected, at least %4 required)</translation>
        </message>
        <message>
            <source>投影</source>
            <translation>projective</translation>
        </message>
        <message>
            <source>仿射</source>
            <translation>affine</translation>
        </message>
        <message>
            <source>这些点解不出标定：%1</source>
            <translation>These points cannot produce a calibration: %1</translation>
        </message>
        <message>
            <source>点不能排在一条直线上，也不能挤在同一小块——把平台走成一个铺开的「井」字，覆盖画面四角</source>
            <translation>The points must not lie on one straight line or bunch up in one small area — move the stage through a spread-out 3×3 grid that covers the four corners of the image</translation>
        </message>
        <message>
            <source>第 %1 个点很可能采错了（残差 %2 mm，把它排除后总残差能好 %3 倍）：像素来自%4、机械坐标来自%5——先核对机械坐标有没有输错位，再重采这一个点</source>
            <translation>Point %1 was probably captured wrongly (residual %2 mm; excluding it improves the total residual by a factor of %3): pixels from %4, machine coordinates from %5 — first check whether the machine coordinates were mistyped, then recapture this one point</translation>
        </message>
        <message>
            <source>这些点只盖住画面的 %1%%：标定在这一小块内准，一外插到画面别处就废——把平台走开，覆盖到四角</source>
            <translation>These points cover only %1%% of the image: the calibration is accurate inside this small area but useless once extrapolated to the rest of the image — move the stage further out so the points cover the four corners</translation>
        </message>
        <message>
            <source>%1 个点，残差 RMS %2 mm、最大 %3 mm，可以保存</source>
            <translation>%1 points, residual RMS %2 mm, max %3 mm; ready to save</translation>
        </message>
        <message>
            <source>%1 个点，残差 RMS %2 mm、最大 %3 mm；有 %4 条建议待处理</source>
            <translation>%1 points, residual RMS %2 mm, max %3 mm; %4 suggestions to deal with</translation>
        </message>
    </context>
    <context>
        <name>CalibQuality</name>
        <message>
            <source>焦距</source>
            <translation>Focal length</translation>
        </message>
        <message>
            <source>放大倍率</source>
            <translation>Magnification</translation>
        </message>
        <message>
            <source>畸变系数 κ</source>
            <translation>Distortion coefficient κ</translation>
        </message>
        <message>
            <source>径向畸变 K1</source>
            <translation>Radial distortion K1</translation>
        </message>
        <message>
            <source>径向畸变 K2</source>
            <translation>Radial distortion K2</translation>
        </message>
        <message>
            <source>径向畸变 K3</source>
            <translation>Radial distortion K3</translation>
        </message>
        <message>
            <source>切向畸变 P1</source>
            <translation>Tangential distortion P1</translation>
        </message>
        <message>
            <source>切向畸变 P2</source>
            <translation>Tangential distortion P2</translation>
        </message>
        <message>
            <source>像面距</source>
            <translation>Image plane distance</translation>
        </message>
        <message>
            <source>像面倾角</source>
            <translation>Image plane tilt</translation>
        </message>
        <message>
            <source>像面旋转角</source>
            <translation>Image plane rotation</translation>
        </message>
        <message>
            <source>像元宽 Sx</source>
            <translation>Pixel width Sx</translation>
        </message>
        <message>
            <source>像元高 Sy</source>
            <translation>Pixel height Sy</translation>
        </message>
        <message>
            <source>主点列 Cx</source>
            <translation>Principal point column Cx</translation>
        </message>
        <message>
            <source>主点行 Cy</source>
            <translation>Principal point row Cy</translation>
        </message>
        <message>
            <source>图宽</source>
            <translation>Image width</translation>
        </message>
        <message>
            <source>图高</source>
            <translation>Image height</translation>
        </message>
        <message>
            <source>未知参数</source>
            <translation>Unknown parameter</translation>
        </message>
        <message>
            <source>未知镜头型号：%1</source>
            <translation>Unknown lens model: %1</translation>
        </message>
        <message>
            <source>图像尺寸非法 %1×%2</source>
            <translation>Invalid image size %1×%2</translation>
        </message>
        <message>
            <source>没有可评估的姿态</source>
            <translation>No poses to evaluate</translation>
        </message>
        <message>
            <source>内参格式不认识（长度 %1）</source>
            <translation>Unrecognized intrinsics format (length %1)</translation>
        </message>
        <message>
            <source>型号 %1 应有 %2 个内参，实得数值 %3 个、标准差 %4 个（标准差应为 %2 或 %5 个）</source>
            <translation>Lens model %1 should have %2 intrinsic parameters, but got %3 values and %4 standard deviations (there should be %2 or %5 standard deviations)</translation>
        </message>
        <message>
            <source>重投影误差 %1 px 远超经验值 0.1 px：先确认板描述文件与手上这块板确实是同一规格，再看图是否清晰、有无反光</source>
            <translation>Reprojection error %1 px is far above the rule-of-thumb 0.1 px: first make sure the plate description file really matches the plate in hand, then check that the images are sharp and free of reflections</translation>
        </message>
        <message>
            <source>所有姿态的倾角都挤在 %1° 以内：把板明显斜过来（前后、左右各倾 30–45°，两个方向各至少 4 张）再补拍，否则焦距与工作距离在数学上分不开</source>
            <translation>All poses are tilted within %1°: tilt the plate clearly (30–45° forward/back and left/right, at least 4 images in each direction) and shoot more, otherwise focal length and working distance cannot be separated mathematically</translation>
        </message>
        <message>
            <source>前后倾（绕水平轴）落在 30–45° 的姿态 %1 张、左右倾（绕竖直轴）%2 张，官方建议两个方向各至少 4 张：补拍几张明显斜过来的；景深不够斜不到这么多时，至少斜到装置允许的最大角</source>
            <translation>%1 poses tilted forward/back (about the horizontal axis) by 30–45° and %2 tilted left/right (about the vertical axis); MVTec recommends at least 4 in each direction: shoot a few clearly tilted ones; if the depth of field does not allow that much tilt, tilt at least as far as the setup permits</translation>
        </message>
        <message>
            <source>只有 %1 个姿态：%2</source>
            <translation>Only %1 poses: %2</translation>
        </message>
        <message>
            <source>第 %1 张：标志点平均直径 %2 px，官方要求每张 ≥ 20 px（文档称这一条是标定成功的必要条件）：把板拉近、换标志点更大的板，或提高分辨率</source>
            <translation>Image %1: mean mark diameter %2 px; MVTec requires ≥ 20 px in every image (the documentation calls this a necessary condition for a successful calibration): move the plate closer, use a plate with larger marks, or increase the resolution</translation>
        </message>
        <message>
            <source>第 %1 张：标志点周围过曝（亮侧灰度 &gt; 240，单张最多 %2 个点）：降低曝光或光源亮度、避开反光——文档要求板面亮处不超过 240，标志点附近尤其不能</source>
            <translation>Image %1: overexposed around the marks (bright side gray &gt; 240, up to %2 marks per image): reduce exposure or light intensity and avoid reflections — the documentation requires bright areas of the plate to stay below 240, especially near the marks</translation>
        </message>
        <message>
            <source>第 %1 张：标志点对比度最低只有 %2 灰度（官方建议 ≥ 100）：加亮光源或加大曝光 / 增益；文档明确不要靠事后预处理去拉对比度</source>
            <translation>Image %1: the lowest mark contrast is only %2 gray levels (MVTec recommends ≥ 100): brighten the light or raise exposure / gain; the documentation explicitly advises against stretching contrast by preprocessing afterwards</translation>
        </message>
        <message>
            <source>第 %1 张：板面亮度不均（各标志点亮侧灰度跨度最大 %2，官方经验值 ≤ 45）：把打光做匀、避开反光</source>
            <translation>Image %1: uneven plate brightness (bright-side gray spread across the marks up to %2; MVTec rule of thumb ≤ 45): even out the lighting and avoid reflections</translation>
        </message>
        <message>
            <source>第 %1 张不是 8 位图：对比度、过曝、均匀度没有查（官方门槛按 8 位图给出）</source>
            <translation>Image %1 is not an 8-bit image: contrast, overexposure and uniformity were not checked (MVTec's thresholds are given for 8-bit images)</translation>
        </message>
        <message>
            <source>观测只盖住画面的 %1%%、四个角覆盖到 %2 个：把板挪到画面四角与边缘各拍一张，边缘的畸变现在是外插出来的，没有观测支撑</source>
            <translation>Observations cover only %1%% of the image and reach %2 of the four corners: move the plate to each corner and edge of the image and take one image at each; the distortion at the edges is currently extrapolated, with no observations to support it</translation>
        </message>
        <message>
            <source>焦距/放大倍率的相对不确定度 %1%%：它直接乘进每一个读数，增加姿态数与倾角差异是唯一有效的办法</source>
            <translation>Relative uncertainty of focal length / magnification is %1%%: it multiplies directly into every reading, and adding poses with more varied tilts is the only effective remedy</translation>
        </message>
        <message>
            <source>标定可用：重投影 %1 px，%2 个姿态，覆盖 %3%%，倾角跨度 %4°</source>
            <translation>Calibration usable: reprojection %1 px, %2 poses, coverage %3%%, tilt span %4°</translation>
        </message>
        <message>
            <source>；另有 %1 条采图建议，见下方</source>
            <translation>; %1 more image-acquisition suggestions below</translation>
        </message>
        <message>
            <source>标定不达标：重投影 %1 px，%2 个姿态，覆盖 %3%%，倾角跨度 %4°；见下方 %5 条建议</source>
            <translation>Calibration below standard: reprojection %1 px, %2 poses, coverage %3%%, tilt span %4°; see the %5 suggestions below</translation>
        </message>
        <message>
            <source>质量评估失败：%1</source>
            <translation>Quality assessment failed: %1</translation>
        </message>
    </context>
    <context>
        <name>CalibSolver</name>
        <message>
            <source>内部错误：输出为空</source>
            <translation>Internal error: the output is null</translation>
        </message>
        <message>
            <source>比例标定：已知长度必须是有限正数</source>
            <translation>Scale calibration: the known length must be a finite positive number</translation>
        </message>
        <message>
            <source>比例标定：像素长度必须是有限正数（量到 %1，多半是这一段没量着）</source>
            <translation>Scale calibration: the pixel length must be a finite positive number (measured %1; most likely this segment was not actually measured)</translation>
        </message>
        <message>
            <source>未知镜头型号：%1</source>
            <translation>Unknown lens model: %1</translation>
        </message>
        <message>
            <source>标定板标定至少要 %1 张不同姿态的图，收到 %2 张</source>
            <translation>Plate calibration needs at least %1 images in different poses; got %2</translation>
        </message>
        <message>
            <source>标定板描述文件不存在：%1</source>
            <translation>Plate description file not found: %1</translation>
        </message>
        <message>
            <source>参考姿态序号 %1 超出范围（共 %2 张）</source>
            <translation>Reference pose index %1 is out of range (%2 images in total)</translation>
        </message>
        <message>
            <source>第一张标定图尺寸非法</source>
            <translation>The first calibration image has an invalid size</translation>
        </message>
        <message>
            <source>第 %1 张：默认参数没找到板（%2），加大平滑 %3=%4 后找到——这张多半偏噪或偏暗，建议按采图建议重拍</source>
            <translation>Image %1: the plate was not found with default parameters (%2) but was found after increasing smoothing %3=%4 — this image is probably noisy or dark; consider reshooting it following the acquisition suggestions</translation>
        </message>
        <message>
            <source>只在 %1 张图里找到标定板（至少要 %2 张）：检查板是否拍全、有无反光、板描述文件是否与实物一致</source>
            <translation>The calibration plate was found in only %1 images (at least %2 needed): check that the whole plate is captured, that there are no reflections, and that the plate description file matches the actual plate</translation>
        </message>
        <message>
            <source>参考姿态那张图（第 %1 张）没找到标定板，换一张作参考或重拍这一张</source>
            <translation>The calibration plate was not found in the reference pose image (image %1): use another image as the reference, or retake this one</translation>
        </message>
        <message>
            <source>标定结果的内参格式不认识（长度 %1）</source>
            <translation>Unrecognized intrinsics format in the calibration result (length %1)</translation>
        </message>
        <message>
            <source>标定失败：%1</source>
            <translation>Calibration failed: %1</translation>
        </message>
        <message>
            <source>没有标定</source>
            <translation>Not calibrated</translation>
        </message>
        <message>
            <source>标称长度必须是有限正数，收到 %1</source>
            <translation>The nominal length must be a finite positive number; got %1</translation>
        </message>
        <message>
            <source>这两个像素点映不到世界平面</source>
            <translation>These two pixel points cannot be mapped onto the world plane</translation>
        </message>
        <message>
            <source>留出法：训练张数要在 %1 到 %2 之间，收到 %3</source>
            <translation>Hold-out: the number of training images must be between %1 and %2; got %3</translation>
        </message>
        <message>
            <source>训练集标定失败：%1</source>
            <translation>Calibration on the training set failed: %1</translation>
        </message>
        <message>
            <source>留出集里一张也没找到标定板</source>
            <translation>The calibration plate was not found in any hold-out image</translation>
        </message>
        <message>
            <source>取不到标定板的标记点真值</source>
            <translation>Cannot get the ground-truth mark positions of the calibration plate</translation>
        </message>
        <message>
            <source>留出集上一个点也没能换算，给不出精度</source>
            <translation>Not a single point in the hold-out set could be converted, so no accuracy can be given</translation>
        </message>
        <message>
            <source>留出法校验失败：%1</source>
            <translation>Hold-out verification failed: %1</translation>
        </message>
        <message>
            <source>编码棋盘格标定至少要 %1 张**不同姿态**的图，收到 %2 张。一张图解不出内参——焦距与工作距离在数学上分不开</source>
            <translation>Coded chessboard calibration needs at least %1 images in **different poses**; got %2. A single image cannot solve the intrinsics — focal length and working distance cannot be separated mathematically</translation>
        </message>
        <message>
            <source>第一张图尺寸非法</source>
            <translation>The first image has an invalid size</translation>
        </message>
        <message>
            <source>只找到 %1 个角点（至少要 4 个）</source>
            <translation>Only %1 corner points found (at least 4 needed)</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>第 %1 张：%2</source>
            <translation>Image %1: %2</translation>
        </message>
        <message>
            <source>测量面抬高：内部错误，输出为空</source>
            <translation>Measuring-plane offset: internal error, empty output</translation>
        </message>
        <message>
            <source>测量面抬高必须是有限数，收到 %1 mm</source>
            <translation>The measuring-plane offset must be a finite number; got %1 mm</translation>
        </message>
        <message>
            <source>测量面抬高：位姿必须是 7 元，收到 %1 元</source>
            <translation>Measuring-plane offset: the pose must have 7 elements; got %1</translation>
        </message>
        <message>
            <source>测量面抬高：位姿含非有限数</source>
            <translation>Measuring-plane offset: the pose contains non-finite values</translation>
        </message>
        <message>
            <source>测量面抬高：参考姿态的板面几乎与光轴平行（法线与光轴夹角 %1°），判不出哪边朝镜头</source>
            <translation>Measuring-plane offset: the reference pose's plate is almost parallel to the optical axis (normal-to-axis angle %1°), so it cannot tell which side faces the lens</translation>
        </message>
        <message>
            <source>测量面抬高 %1 mm 会越过镜头的投影中心（板面离投影中心只有 %2 mm），请核对板厚与工件高</source>
            <translation>A measuring-plane offset of %1 mm would pass the lens's projection center (the plate is only %2 mm from it): check the plate thickness and part height</translation>
        </message>
        <message>
            <source>测量面抬高失败：%1</source>
            <translation>Measuring-plane offset failed: %1</translation>
        </message>
        <message>
            <source>角点太少</source>
            <translation>too few corners</translation>
        </message>
        <message>
            <source>只有 %1 张图检出可用（至少要 %2 张）。%3</source>
            <translation>Only %1 images gave usable detections (at least %2 needed). %3</translation>
        </message>
        <message>
            <source>参考姿态那张图（第 %1 张）没检出板，换一张作参考</source>
            <translation>The board was not detected in the reference pose image (image %1): use another image as the reference</translation>
        </message>
        <message>
            <source>全部图加起来只看到 %1 个格点，太少</source>
            <translation>All images together show only %1 grid points, which is too few</translation>
        </message>
        <message>
            <source>编码棋盘格标定失败：%1</source>
            <translation>Coded chessboard calibration failed: %1</translation>
        </message>
    </context>
    <context>
        <name>CalibTable</name>
        <message>
            <source>比例标定：mm/px 必须是有限正数，收到 %1</source>
            <translation>Scale calibration: mm/px must be a finite positive number; got %1</translation>
        </message>
        <message>
            <source>%1点标定至少要 %2 个点，收到 %3 个</source>
            <translation>The %1 N-point calibration needs at least %2 points; got %3</translation>
        </message>
        <message>
            <source>投影</source>
            <translation>projective</translation>
        </message>
        <message>
            <source>仿射</source>
            <translation>affine</translation>
        </message>
        <message>
            <source>N 点标定：第 %1 个点含非有限数</source>
            <translation>N-point calibration: point %1 contains a non-finite number</translation>
        </message>
        <message>
            <source>标定板标定：未知镜头型号 %1</source>
            <translation>Plate calibration: unknown lens model %1</translation>
        </message>
        <message>
            <source>标定板标定：型号 %1 的内参应为 %2 个数，收到 %3 个</source>
            <translation>Plate calibration: lens model %1 should have %2 intrinsic values; got %3</translation>
        </message>
        <message>
            <source>标定板标定：内参含非有限数</source>
            <translation>Plate calibration: the intrinsics contain a non-finite number</translation>
        </message>
        <message>
            <source>标定板标定：位姿必须是 7 元有限数，收到 %1 元</source>
            <translation>Plate calibration: the pose must be 7 finite numbers; got %1</translation>
        </message>
        <message>
            <source>标定板标定：图像尺寸非法 %1×%2</source>
            <translation>Plate calibration: invalid image size %1×%2</translation>
        </message>
        <message>
            <source>标定模型退化：锚点 (%1, %2) 处的雅可比行列式为 0，多半是标定点共线或全部重合</source>
            <translation>Degenerate calibration model: the Jacobian determinant at anchor (%1, %2) is 0; most likely the calibration points are collinear or all coincide</translation>
        </message>
        <message>
            <source>标定模型构造失败：%1</source>
            <translation>Failed to build the calibration model: %1</translation>
        </message>
        <message>
            <source>标定板标定：整幅图上只有 %1 个点映射成功，无法拟一阶近似</source>
            <translation>Plate calibration: only %1 points across the whole image mapped successfully, so no first-order approximation can be fitted</translation>
        </message>
        <message>
            <source>标定板标定：一阶近似拟合失败：%1</source>
            <translation>Plate calibration: fitting the first-order approximation failed: %1</translation>
        </message>
        <message>
            <source>标定文件写不了：%1（%2）</source>
            <translation>Cannot open the calibration file for writing: %1 (%2)</translation>
        </message>
        <message>
            <source>标定文件写入失败：%1</source>
            <translation>Writing the calibration file failed: %1</translation>
        </message>
        <message>
            <source>标定文件提交失败：%1（%2）</source>
            <translation>Committing the calibration file failed: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>CaliperArrayParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×搜索半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × "Search half-length" (currently %2)</translation>
        </message>
        <message>
            <source>单边模式不支持 *_strongest（当前边极性 %1）：measure_pos 只认 all/positive/negative</source>
            <translation>"Single edge position" mode does not support *_strongest ("Edge polarity" is %1): measure_pos accepts only all/positive/negative</translation>
        </message>
        <message>
            <source>路径两端点重合（(%1, %2)）：方向没有定义，N 个卡尺会全挤在一点</source>
            <translation>The two path endpoints coincide ((%1, %2)): the direction is undefined, and all N calipers would pile up at one point</translation>
        </message>
        <message>
            <source>圆弧起止角相等（都是 %1°）：所有卡尺会重合在一处；整圈请填 0 与 360</source>
            <translation>"Start angle" and "End angle" of the arc are equal (both %1°): all calipers would land on the same spot; for a full circle enter 0 and 360</translation>
        </message>
    </context>
    <context>
        <name>CaliperArrayTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>路径经基准变换后退化成一点：基准矩阵可能是奇异的</source>
            <translation>The path collapsed to a point after the base transform: the base matrix may be singular</translation>
        </message>
        <message>
            <source>%1 个卡尺一处也没量到（threshold=%2）：检查阈值、搜索半长与路径位置</source>
            <translation>None of the %1 calipers measured anything (threshold=%2): check "Min edge amplitude", "Search half-length" and the path position</translation>
        </message>
        <message>
            <source>阵列不合格：量到 %1/%2，最小 %3、最大 %4、极差 %5</source>
            <translation>Array NG: %1/%2 measured, min %3, max %4, range %5</translation>
        </message>
    </context>
    <context>
        <name>CaliperParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × the measure half-length (currently %2)</translation>
        </message>
        <message>
            <source>单边模式不支持 *_strongest（当前边极性 %1）：measure_pos 只认 all/positive/negative</source>
            <translation>"Single edge position" mode does not support *_strongest ("Edge polarity" is %1): measure_pos accepts only all/positive/negative</translation>
        </message>
    </context>
    <context>
        <name>CaliperTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>量测框超出图像（定位是否失败？）中心 (%1, %2)，图 %3×%4</source>
            <translation>The measure rectangle extends outside the image (did locating fail?): center (%1, %2), image %3×%4</translation>
        </message>
        <message>
            <source>量不到边（threshold=%1）</source>
            <translation>No edge found (threshold=%1)</translation>
        </message>
        <message>
            <source>量不到边对（threshold=%1）</source>
            <translation>No edge pair found (threshold=%1)</translation>
        </message>
    </context>
    <context>
        <name>CameraSpec</name>
        <message>
            <source>features.%1 必须是字符串/数字/布尔</source>
            <translation>features.%1 must be a string, number or boolean</translation>
        </message>
        <message>
            <source>pOut 为空</source>
            <translation>pOut is null</translation>
        </message>
        <message>
            <source>brand 必须是字符串</source>
            <translation>brand must be a string</translation>
        </message>
        <message>
            <source>serial 必须是字符串</source>
            <translation>serial must be a string</translation>
        </message>
        <message>
            <source>triggerLine 必须是字符串</source>
            <translation>triggerLine must be a string</translation>
        </message>
        <message>
            <source>%1 必须是字符串</source>
            <translation>%1 must be a string</translation>
        </message>
        <message>
            <source>poolBlocks 必须在 [1,64]，当前 %1</source>
            <translation>poolBlocks must be within [1,64] (currently %1)</translation>
        </message>
        <message>
            <source>expectedFps 不能为负或非数值</source>
            <translation>expectedFps cannot be negative or non-numeric</translation>
        </message>
        <message>
            <source>features 必须是对象</source>
            <translation>features must be an object</translation>
        </message>
    </context>
    <context>
        <name>CameraSupervisor</name>
        <message>
            <source>判定掉线</source>
            <translation>detected as disconnected</translation>
        </message>
    </context>
    <context>
        <name>CavityAssign</name>
        <message>
            <source>未找到（minScore=%1）</source>
            <translation>Not found (minScore=%1)</translation>
        </message>
        <message>
            <source>穴位里一个件都没有，没有分数可评</source>
            <translation>No part is in any cavity, so there is no score to judge</translation>
        </message>
        <message>
            <source>空：%1 号</source>
            <translation>Empty cavities: %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>%1 号穴有 %2 个</source>
            <translation>Cavity %1 has %2 parts</translation>
        </message>
        <message>
            <source>穴位外 %1 个</source>
            <translation>%1 not in any cavity</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>%1 空</source>
            <translation>%1 empty</translation>
        </message>
    </context>
    <context>
        <name>CheckItem</name>
        <message>
            <source>%1 号穴</source>
            <translation>cavity %1</translation>
        </message>
    </context>
    <context>
        <name>ColorExtractParams</name>
        <message>
            <source>颜色容差为 0 且要二值输出：只有与参考色逐字节相同的像素才算选中，实拍图上几乎恒为空。先填 60 试</source>
            <translation>"Color tolerance" is 0 while "Output binary selection image" is on: only pixels byte-for-byte identical to the reference color are selected, which on real images is almost always none. Try 60 first</translation>
        </message>
    </context>
    <context>
        <name>ColorExtractTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>输入不是彩色图（只有 %1 个通道）：颜色提取要三通道 RGB 图。请把上游换成彩色相机/彩色图，或者去掉中间那些转灰度的节点</source>
            <translation>The input is not a color image (channels: %1): Color Extract needs a 3-channel RGB image. Switch the upstream to a color camera / color image, or remove the grayscale-conversion nodes in between</translation>
        </message>
    </context>
    <context>
        <name>CommConfig</name>
        <message>
            <source>通道 %1：protocol.checksum 不认识「%2」，只接受 none / bcc / crc16</source>
            <translation>Channel %1: unknown protocol.checksum "%2"; only none / bcc / crc16 are accepted</translation>
        </message>
        <message>
            <source>通道 %1：protocol.terminator 不认识「%2」，只接受 CR / CRLF</source>
            <translation>Channel %1: unknown protocol.terminator "%2"; only CR / CRLF are accepted</translation>
        </message>
        <message>
            <source>comm.channels 必须是数组</source>
            <translation>comm.channels must be an array</translation>
        </message>
        <message>
            <source>comm.channels[%1] 必须是对象</source>
            <translation>comm.channels[%1] must be an object</translation>
        </message>
        <message>
            <source>comm.channels[%1] 缺少 name</source>
            <translation>comm.channels[%1] is missing name</translation>
        </message>
        <message>
            <source>通道 %1：名字重复</source>
            <translation>Channel %1: duplicate name</translation>
        </message>
        <message>
            <source>通道 %1：kind 不认识「%2」，只接受 master / slave</source>
            <translation>Channel %1: unknown kind "%2"; only master / slave are accepted</translation>
        </message>
        <message>
            <source>通道 %1：transport.type 不认识「%2」，只接受 tcpClient / tcpServer / serial / udp</source>
            <translation>Channel %1: unknown transport.type "%2"; only tcpClient / tcpServer / serial / udp are accepted</translation>
        </message>
        <message>
            <source>通道 %1：从站必须用 tcpServer 传输，收到「%2」</source>
            <translation>Channel %1: slaves must use the tcpServer transport, got "%2"</translation>
        </message>
        <message>
            <source>通道 %1：serial 传输的 transport.port 要填串口名（如 COM3），不是数字端口</source>
            <translation>Channel %1: for the serial transport, transport.port must be a serial port name (such as COM3), not a numeric port</translation>
        </message>
        <message>
            <source>通道 %1：波特率 %2 非法</source>
            <translation>Channel %1: invalid baud rate %2</translation>
        </message>
        <message>
            <source>通道 %1：数据位 %2 越界，只接受 5–8</source>
            <translation>Channel %1: data bits %2 out of range; only 5–8 are accepted</translation>
        </message>
        <message>
            <source>通道 %1：校验位「%2」不认识，只接受 none / even / odd</source>
            <translation>Channel %1: unknown parity "%2"; only none / even / odd are accepted</translation>
        </message>
        <message>
            <source>通道 %1：停止位「%2」不认识，只接受 1 / 1.5 / 2</source>
            <translation>Channel %1: unknown stop bits "%2"; only 1 / 1.5 / 2 are accepted</translation>
        </message>
        <message>
            <source>通道 %1：流控「%2」不认识，只接受 none / hardware / software</source>
            <translation>Channel %1: unknown flow control "%2"; only none / hardware / software are accepted</translation>
        </message>
        <message>
            <source>通道 %1：tcpClient 传输缺少 transport.host</source>
            <translation>Channel %1: the tcpClient transport is missing transport.host</translation>
        </message>
        <message>
            <source>通道 %1：udp 传输缺少 transport.host</source>
            <translation>Channel %1: the udp transport is missing transport.host</translation>
        </message>
        <message>
            <source>通道 %1：transport.port 为 %2，应在 %3–65535</source>
            <translation>Channel %1: transport.port is %2; it must be within %3–65535</translation>
        </message>
        <message>
            <source>通道 %1：protocol.type 不认识「%2」，只接受 modbusTcp / modbusRtu / mc3e / pcLink / pcLinkBv / ascii</source>
            <translation>Channel %1: unknown protocol.type "%2"; only modbusTcp / modbusRtu / mc3e / pcLink / pcLinkBv / ascii are accepted</translation>
        </message>
        <message>
            <source>通道 %1：从站本切片只支持 modbusTcp 协议，收到「%2」</source>
            <translation>Channel %1: slave channels currently support only the modbusTcp protocol, got "%2"</translation>
        </message>
        <message>
            <source>通道 %1：protocol.unitId 为 %2，应在 0–255</source>
            <translation>Channel %1: protocol.unitId is %2; it must be within 0–255</translation>
        </message>
    </context>
    <context>
        <name>CommDryRun</name>
        <message>
            <source>通道 %1：协议「%2」无法实例化</source>
            <translation>Channel %1: protocol "%2" cannot be instantiated</translation>
        </message>
        <message>
            <source>方案 comm 段有误：%1</source>
            <translation>The recipe's comm section is wrong: %1</translation>
        </message>
        <message>
            <source>从站通道：试跑不开监听（PLC 读写的是产线进程里的映像）</source>
            <translation>slave channel: trial runs do not start listening (the PLC reads and writes the register image held by the production process)</translation>
        </message>
        <message>
            <source>监听型主站通道：试跑不开监听（会与产线抢端口）</source>
            <translation>listening master channel: trial runs do not start listening (it would compete with the production line for the port)</translation>
        </message>
    </context>
    <context>
        <name>CommPool</name>
        <message>
            <source>通道 %1 不存在：本方案的 comm 段没有定义任何通道</source>
            <translation>Channel %1 does not exist: the comm section of this recipe defines no channels</translation>
        </message>
        <message>
            <source>通道 %1 不存在，本方案有：%2</source>
            <translation>Channel %1 does not exist; this recipe has: %2</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>通道 %1：协议「%2」无法实例化</source>
            <translation>Channel %1: protocol "%2" cannot be instantiated</translation>
        </message>
        <message>
            <source>未知通道类型</source>
            <translation>Unknown channel type</translation>
        </message>
    </context>
    <context>
        <name>ConditionTool</name>
        <message>
            <source>没选条件源（要写成「节点.字段」，例如「形状匹配.templateName」）</source>
            <translation>"Condition source" is not set (write it as "node.field", e.g. "Shape Match.templateName")</translation>
        </message>
        <message>
            <source>比较值没填</source>
            <translation>"Compare value" is empty</translation>
        </message>
        <message>
            <source>条件源「%1」这一件没有值——字段名写错了，或者「%2」不输出这个字段</source>
            <translation>Condition source "%1" has no value for this part — the field name is wrong, or "%2" does not output this field</translation>
        </message>
        <message>
            <source>条件源「%1」这一件只有 %2 个值，取不到第 %3 个</source>
            <translation>Condition source "%1" has only %2 value(s) for this part, so there is no value %3</translation>
        </message>
        <message>
            <source>条件源的值「%1」不是真 / 假——文字请用「等于」比较</source>
            <translation>The condition source value "%1" is not true/false — compare text with "equals"</translation>
        </message>
    </context>
    <context>
        <name>ContourDefectParams</name>
        <message>
            <source>形状「%1」不支持拟合算法「%2」，可选：%3。HALCON 的稳健算法名三种形状各不相同：直线 tukey/huber、圆 atukey/geotukey、椭圆 ftukey/geotukey</source>
            <translation>Shape "%1" does not support the fit algorithm "%2"; available: %3. The HALCON robust algorithm names differ by shape: line tukey/huber, circle atukey/geotukey, ellipse ftukey/geotukey</translation>
        </message>
        <message>
            <source>提边高阈值 %1 必须大于低阈值 %2：canny 的滞后阈值，高的决定起点、低的决定跟多远</source>
            <translation>"Edge high threshold" (%1) must be greater than "Edge low threshold" (%2): they are canny hysteresis thresholds; the high one decides where an edge starts, the low one how far it is followed</translation>
        </message>
    </context>
    <context>
        <name>ContourDefectTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>检测区域中心 (%1, %2) 被基准推出图外</source>
            <translation>The inspection region center (%1, %2) was pushed outside the image by the base</translation>
        </message>
        <message>
            <source>提边超时（edges_sub_pix 超过 %1 ms）没提完：缩小检测区域、调高提边阈值，或调大「单帧提边上限」</source>
            <translation>Edge extraction timed out (edges_sub_pix exceeded %1 ms) before finishing: shrink the inspection region, raise the edge thresholds, or increase "Edge extraction limit per frame"</translation>
        </message>
        <message>
            <source>区域内提不到够长的轮廓（最短轮廓 %1 px）：检查提边阈值与区域位置</source>
            <translation>No sufficiently long contour in the region ("Min contour length" %1 px): check the edge thresholds and the region position</translation>
        </message>
        <message>
            <source>轮廓点太少（%1 个），拟合不了</source>
            <translation>Too few contour points (%1) to fit</translation>
        </message>
        <message>
            <source>椭圆拟合失败（半轴 %1 / %2）：轮廓点不足或不成椭圆</source>
            <translation>Ellipse fit failed (semi-axes %1 / %2): not enough contour points, or the contour is not elliptical</translation>
        </message>
        <message>
            <source>轮廓有缺陷：%1 处，毛刺 %2、缺口 %3、最长 %4</source>
            <translation>Contour defects: %1; max burr %2, max notch %3, longest %4</translation>
        </message>
    </context>
    <context>
        <name>DataCodeParams</name>
        <message>
            <source>未知二维码类型：%1</source>
            <translation>Unknown 2D code type: %1</translation>
        </message>
        <message>
            <source>码文正则不合法：%1（位置 %2）</source>
            <translation>Invalid "Text regex": %1 (at position %2)</translation>
        </message>
        <message>
            <source>module_size_max=%1 小于 module_size_min=%2</source>
            <translation>module_size_max=%1 is less than module_size_min=%2</translation>
        </message>
        <message>
            <source>symbol_size_max=%1 小于 symbol_size_min=%2</source>
            <translation>symbol_size_max=%1 is less than symbol_size_min=%2</translation>
        </message>
    </context>
    <context>
        <name>DataCodeTool</name>
        <message>
            <source>参数 %1 对码制 %2 不可用：%3</source>
            <translation>Parameter %1 is not available for code type %2: %3</translation>
        </message>
        <message>
            <source>建立 %1 模型失败：%2</source>
            <translation>Failed to create the %1 model: %2</translation>
        </message>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>搜索被外部中止，读到的只是中止前的部分结果</source>
            <translation>The search was aborted externally; only the results found before the abort were read</translation>
        </message>
        <message>
            <source>搜索超时中止（解码超时 %1 ms 用完），读到的只是中止前的部分结果：调大「解码超时」、缩小读码区域，或降一档识别档位</source>
            <translation>The search timed out (the %1 ms decode timeout ran out); only the results found before that were read: increase "Decode timeout", shrink the reading region, or lower the recognition level by one</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>%1 个码不可分级：HALCON 返回 -1（符号连同静区不全在图内，或模块小于 4 px）——读码区域与图像边缘都要给静区留余量</source>
            <translation>%1 codes cannot be graded: HALCON returned -1 (the symbol with its quiet zone is not fully inside the image, or modules are smaller than 4 px) — leave room for the quiet zone at both the reading region and the image border</translation>
        </message>
    </context>
    <context>
        <name>DeblurTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>去模糊没有产出图像</source>
            <translation>Deblur produced no image</translation>
        </message>
        <message>
            <source>去模糊失败：%1</source>
            <translation>Deblur failed: %1</translation>
        </message>
        <message>
            <source>去模糊失败：未知异常</source>
            <translation>Deblur failed: unknown exception</translation>
        </message>
    </context>
    <context>
        <name>DeformableMatchParams</name>
        <message>
            <source>模型区域太小（%1×%2）：至少 16×16</source>
            <translation>"Model region" is too small (%1×%2): it must be at least 16×16</translation>
        </message>
        <message>
            <source>scaleMax（%1）不能小于 scaleMin（%2）</source>
            <translation>scaleMax (%1) cannot be less than scaleMin (%2)</translation>
        </message>
        <message>
            <source>scaleColMax（%1）不能小于 scaleColMin（%2）</source>
            <translation>scaleColMax (%1) cannot be less than scaleColMin (%2)</translation>
        </message>
    </context>
    <context>
        <name>DeformableMatchTool</name>
        <message>
            <source>refImage 为空，无法训练</source>
            <translation>refImage is empty; cannot train</translation>
        </message>
        <message>
            <source>训练失败：%1</source>
            <translation>Training failed: %1</translation>
        </message>
        <message>
            <source>写模型文件失败：%1</source>
            <translation>Failed to write the model file: %1</translation>
        </message>
        <message>
            <source>写模型元数据失败：%1</source>
            <translation>Failed to write the model metadata: %1</translation>
        </message>
        <message>
            <source>提交模型文件失败：%1</source>
            <translation>Failed to commit the model file: %1</translation>
        </message>
        <message>
            <source>模型文件不存在：%1</source>
            <translation>Model file not found: %1</translation>
        </message>
        <message>
            <source>读不了元数据：%1</source>
            <translation>Cannot read the metadata: %1</translation>
        </message>
        <message>
            <source>模型文件是按「%1」模式训的，当前模式是「%2」，请重训</source>
            <translation>The model file was trained in "%1" mode, but the current mode is "%2"; retrain</translation>
        </message>
        <message>
            <source>读模型失败：%1</source>
            <translation>Failed to read the model: %1</translation>
        </message>
        <message>
            <source>trainRequest 递增了但 refImage 为空，无法训练</source>
            <translation>trainRequest was incremented but refImage is empty; cannot train</translation>
        </message>
        <message>
            <source>未训练：模式/模型区域/建模参数已改而没有参考图可重训——请填 refImage 或递增 trainRequest 重训</source>
            <translation>Not trained: the mode / model region / model parameters changed and there is no reference image to retrain from — set refImage, or increment trainRequest to retrain</translation>
        </message>
        <message>
            <source>未训练：没有模型文件也没有参考图</source>
            <translation>Not trained: no model file and no reference image</translation>
        </message>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>穴位容差 %1 大于相邻穴间距的一半，按 %2 算</source>
            <translation>Cavity tolerance %1 is more than half the spacing between neighbouring cavities; using %2</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>DlAnomalyTool</name>
        <message>
            <source>这个交付包里没有异常阈值：请在「异常阈值」里填一个（分数大于它判 NG）</source>
            <translation>This delivery package has no anomaly threshold: enter one in "Anomaly threshold" (a score above it fails)</translation>
        </message>
        <message>
            <source>判定线 %1（节点上填的）</source>
            <translation>Threshold %1 (entered on the node)</translation>
        </message>
        <message>
            <source>判定线 %1（交付包里的）</source>
            <translation>Threshold %1 (from the delivery package)</translation>
        </message>
    </context>
    <context>
        <name>DlClassifyTool</name>
        <message>
            <source>合格类别「%1」不在这个包的类别里（包里有：%2）</source>
            <translation>Pass class "%1" is not one of this package's classes (the package has: %2)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>判为「%1」（合格：%2）</source>
            <translation>Classified as "%1" (pass: %2)</translation>
        </message>
    </context>
    <context>
        <name>DlNode</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>检测框的中心被推出图外，没推理</source>
            <translation>The center of the inspection box was pushed outside the image; no inference was run</translation>
        </message>
    </context>
    <context>
        <name>DlPackage</name>
        <message>
            <source>分类</source>
            <translation>classification</translation>
        </message>
        <message>
            <source>检测</source>
            <translation>detection</translation>
        </message>
        <message>
            <source>分割</source>
            <translation>segmentation</translation>
        </message>
        <message>
            <source>异常检测</source>
            <translation>anomaly detection</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>unknown</translation>
        </message>
        <message>
            <source>输出指针为空</source>
            <translation>Output pointer is null</translation>
        </message>
        <message>
            <source>还没选模型交付包目录</source>
            <translation>No model delivery package folder selected yet</translation>
        </message>
        <message>
            <source>打不开交付包清单：%1（选的是不是姊妹项目导出的包目录？）</source>
            <translation>Cannot open the delivery package manifest: %1 (is this a package folder exported by QuartzDeepLearningTool?)</translation>
        </message>
        <message>
            <source>交付包清单不是合法的 JSON 对象：%1（%2）</source>
            <translation>The delivery package manifest is not a valid JSON object: %1 (%2)</translation>
        </message>
        <message>
            <source>交付包格式版本「%1」本机不认（只认 1）——请用匹配的姊妹项目版本重新导出</source>
            <translation>Delivery package format version "%1" is not supported here (only 1) — export it again with a matching QuartzDeepLearningTool version</translation>
        </message>
        <message>
            <source>交付包的模型种类「%1」本机不认</source>
            <translation>The delivery package's model kind "%1" is not supported here</translation>
        </message>
        <message>
            <source>这是 ONNX 包（PyTorch 训的）——这一轮只接 .hdl 包，ONNX 留到 M10；请导出 HALCON 训练的包</source>
            <translation>This is an ONNX package (trained with PyTorch) — only .hdl packages are supported for now, ONNX comes with M10; export a package trained with HALCON</translation>
        </message>
        <message>
            <source>交付包的权重格式「%1」本机不认（只认 hdl）</source>
            <translation>The delivery package's weight format "%1" is not supported here (only hdl)</translation>
        </message>
        <message>
            <source>交付包里没有权重文件「%1」</source>
            <translation>The delivery package has no weight file "%1"</translation>
        </message>
        <message>
            <source>交付包清单里没有类别名（class_names）</source>
            <translation>The delivery package manifest has no class names (class_names)</translation>
        </message>
        <message>
            <source>交付包的输入尺寸不合理：%1 × %2</source>
            <translation>The delivery package's input size is invalid: %1 × %2</translation>
        </message>
        <message>
            <source>交付包的输入通道数 %1 本机不认（只认 1 或 3）</source>
            <translation>The delivery package's input channel count %1 is not supported here (only 1 or 3)</translation>
        </message>
        <message>
            <source>交付包的归一化值域不合理：%1 ~ %2</source>
            <translation>The delivery package's normalization range is invalid: %1 ~ %2</translation>
        </message>
        <message>
            <source>这个包要的预处理「%1」本机不认（本机只做直接拉伸）</source>
            <translation>The preprocessing "%1" this package needs is not supported here (only a direct resize is done here)</translation>
        </message>
        <message>
            <source>图是 %1 通道，模型要 %2 通道——对不上</source>
            <translation>The image has %1 channels but the model needs %2 — they do not match</translation>
        </message>
        <message>
            <source>预处理失败：%1</source>
            <translation>Preprocessing failed: %1</translation>
        </message>
        <message>
            <source>这个包是 TensorRT 优化过的（精度 %1），要用 TensorRT 加速器跑，本机认不到（没有 GPU，或 HALCON 的 AI² TensorRT 插件没装）——在姊妹项目里导出 float32 包</source>
            <translation>This package was optimized with TensorRT (precision %1) and needs the TensorRT accelerator, which this machine does not see (no GPU, or HALCON's AI² TensorRT plugin is not installed) — export a float32 package in QuartzDeepLearningTool</translation>
        </message>
        <message>
            <source>选了 GPU，但本机没有可用的 GPU（深度学习运行时认不到）</source>
            <translation>GPU was selected, but this machine has no usable GPU (the deep learning runtime does not see one)</translation>
        </message>
        <message>
            <source>这个包是 TensorRT 优化过的（精度 %1），只能在 GPU 上跑——设备改成「自动」或「GPU」</source>
            <translation>This package was optimized with TensorRT (precision %1) and runs only on a GPU — set the device to "Auto" or "GPU"</translation>
        </message>
        <message>
            <source>本机的深度学习运行时认不到 CPU 设备（HALCON 深度学习库没装全？）</source>
            <translation>The deep learning runtime on this machine does not see a CPU device (is the HALCON deep learning library fully installed?)</translation>
        </message>
        <message>
            <source>载入模型失败：%1</source>
            <translation>Failed to load the model: %1</translation>
        </message>
        <message>
            <source>模型还没载入</source>
            <translation>The model is not loaded yet</translation>
        </message>
        <message>
            <source>推理没有结果</source>
            <translation>Inference returned no result</translation>
        </message>
        <message>
            <source>推理失败：%1</source>
            <translation>Inference failed: %1</translation>
        </message>
        <message>
            <source>取输入图失败：%1</source>
            <translation>Failed to get the input image: %1</translation>
        </message>
        <message>
            <source>裁检测框失败：%1</source>
            <translation>Failed to crop the inspection box: %1</translation>
        </message>
        <message>
            <source>这个包是%1模型，本节点要%2模型</source>
            <translation>This package is a %1 model; this node needs a %2 model</translation>
        </message>
        <message>
            <source>清单有 %1 个类别名，模型有 %2 类——包不配套，请重新导出</source>
            <translation>The manifest has %1 class names but the model has %2 classes — the package is inconsistent; export it again</translation>
        </message>
    </context>
    <context>
        <name>DlSegmentTool</name>
        <message>
            <source>缺陷 %1 块，%2 px2</source>
            <translation>%1 defect blobs, %2 px2</translation>
        </message>
    </context>
    <context>
        <name>EdgeImageParams</name>
        <message>
            <source>Canny 低阈（%1）不能高于高阈（%2）：滞后阈值要求高阈在上，否则接不上断头的边</source>
            <translation>"Canny low threshold" (%1) cannot be higher than "Canny high threshold" (%2): hysteresis needs the high threshold on top, otherwise broken edges cannot be joined</translation>
        </message>
    </context>
    <context>
        <name>EdgeImageTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>EdofParams</name>
        <message>
            <source>景深融合至少要 2 个对焦层，现在只列了 %1 个图键</source>
            <translation>Focus Stacking needs at least 2 focus layers, but "Input image keys" lists only %1</translation>
        </message>
        <message>
            <source>对焦层最多 255 个（深度图是 byte，像素值就是层号，再多会被截断），现在列了 %1 个</source>
            <translation>At most 255 focus layers are allowed (the depth map is byte and each pixel value is the layer number, so more would be truncated); %1 are listed</translation>
        </message>
    </context>
    <context>
        <name>EdofTool</name>
        <message>
            <source>没有输入图：%1（景深融合要 %2 层，按「输入图键」里列的顺序）</source>
            <translation>No input image: %1 (Focus Stacking needs %2 layers, in the order listed in "Input image keys")</translation>
        </message>
        <message>
            <source>第 %1 层「%2」是 %3×%4，与第一层的 %5×%6 不一致；景深融合要求 N 层是同一视野、只改对焦距离</source>
            <translation>Layer %1 "%2" is %3×%4, but the first layer is %5×%6; Focus Stacking requires all N layers to share the same field of view, with only the focus distance changed</translation>
        </message>
        <message>
            <source>景深融合需要 HALCON **3D Metrology** 模块授权（不在 Foundation 里）。HALCON 原话：%1</source>
            <translation>Focus Stacking requires a HALCON **3D Metrology** module license (not included in Foundation). HALCON message: %1</translation>
        </message>
        <message>
            <source>HALCON 授权出错（#%1：授权过期、找不到授权或连不上授权服务器）。HALCON 原话：%2</source>
            <translation>HALCON license error (#%1: license expired, no license found, or the license server is unreachable). HALCON says: %2</translation>
        </message>
        <message>
            <source>景深融合失败：%1</source>
            <translation>Focus Stacking failed: %1</translation>
        </message>
        <message>
            <source>景深融合失败：未知异常</source>
            <translation>Focus Stacking failed: unknown exception</translation>
        </message>
    </context>
    <context>
        <name>Expr</name>
        <message>
            <source>第 %1 行第 %2 列：%3</source>
            <translation>line %1, column %2: %3</translation>
        </message>
        <message>
            <source>不是数、真假或文字（%1）</source>
            <translation>is not a number, true/false or text (%1)</translation>
        </message>
        <message>
            <source>不是数、真假或文字（空值）</source>
            <translation>is not a number, true/false or text (null)</translation>
        </message>
        <message>
            <source>引用是空的：要写成 {节点.字段}</source>
            <translation>Empty reference: write it as {node.field}</translation>
        </message>
        <message>
            <source>引用要写成 {节点.字段}：「%1」里没有点</source>
            <translation>A reference must be written as {node.field}: "%1" has no dot</translation>
        </message>
        <message>
            <source>引用缺节点名：「%1」</source>
            <translation>Reference is missing the node name: "%1"</translation>
        </message>
        <message>
            <source>引用缺字段名：「%1」</source>
            <translation>Reference is missing the field name: "%1"</translation>
        </message>
        <message>
            <source>数写错了：「%1」（指数后面要有数字）</source>
            <translation>Invalid number: "%1" (the exponent needs digits)</translation>
        </message>
        <message>
            <source>数写错了：「%1」</source>
            <translation>Invalid number: "%1"</translation>
        </message>
        <message>
            <source>文字没收尾：从这里开始的 %1 没有配对的另一半（文字不能跨行）</source>
            <translation>Unterminated text: the %1 that opens here is never closed (text cannot span lines)</translation>
        </message>
        <message>
            <source>引用里不能再有花括号</source>
            <translation>A reference cannot contain braces</translation>
        </message>
        <message>
            <source>引用缺右花括号：要写成 {节点.字段}</source>
            <translation>Expected "}" to close the reference: write it as {node.field}</translation>
        </message>
        <message>
            <source>比较相等要写 ==（一个 = 不是比较）</source>
            <translation>Equality comparison is written as == (a single = is not a comparison)</translation>
        </message>
        <message>
            <source>「并且」要写 &amp;&amp;</source>
            <translation>Logical AND is written as &amp;&amp;</translation>
        </message>
        <message>
            <source>「或者」要写 ||</source>
            <translation>Logical OR is written as ||</translation>
        </message>
        <message>
            <source>认不得的字符「%1」（引用要写成 {节点.字段}，文字要加引号）</source>
            <translation>Unrecognized character "%1" (write references as {node.field} and put text in quotes)</translation>
        </message>
        <message>
            <source>表达式是空的</source>
            <translation>The expression is empty</translation>
        </message>
        <message>
            <source>多出来的「%1」（前面已经是一个完整的表达式；两段之间少了运算符？）</source>
            <translation>Unexpected "%1" (what precedes it is already a complete expression; is an operator missing between them?)</translation>
        </message>
        <message>
            <source>下标缺右方括号 ]</source>
            <translation>Expected "]" to close the index</translation>
        </message>
        <message>
            <source>缺右括号 )</source>
            <translation>Expected ")"</translation>
        </message>
        <message>
            <source>认不得「%1」：引用要写成 {节点.字段}，函数要带括号，文字要加引号</source>
            <translation>Unrecognized "%1": write references as {node.field}, call functions with parentheses, and put text in quotes</translation>
        </message>
        <message>
            <source>没有函数 %1（能用的：abs sqrt round min max sum avg count contains regex）</source>
            <translation>Unknown function %1 (available: abs sqrt round min max sum avg count contains regex)</translation>
        </message>
        <message>
            <source>%1( 缺右括号 )</source>
            <translation>Expected ")" to close %1(</translation>
        </message>
        <message>
            <source>%1 至少要 %2 个参数</source>
            <translation>%1 needs at least %2 argument(s)</translation>
        </message>
        <message>
            <source>%1 或 %2</source>
            <translation>%1 or %2</translation>
        </message>
        <message>
            <source>%1 要 %2 个参数，给了 %3 个</source>
            <translation>%1 takes %2 argument(s), got %3</translation>
        </message>
        <message>
            <source>这里缺一个值（数、文字、引用、函数或括号）</source>
            <translation>Expected a value here (a number, text, reference, function or parentheses)</translation>
        </message>
        <message>
            <source>负号要数</source>
            <translation>Unary minus needs a number</translation>
        </message>
        <message>
            <source>「!」要真假</source>
            <translation>"!" needs a true/false value</translation>
        </message>
        <message>
            <source>结果表里没有 %1（节点还没跑、分支外，或没有这个字段）</source>
            <translation>%1 is not in the result table (the node has not run yet, is outside the branch, or has no such field)</translation>
        </message>
        <message>
            <source>{%1} 缺值（结果表里这一项是空的）</source>
            <translation>{%1} has no value (this entry in the result table is empty)</translation>
        </message>
        <message>
            <source>{%1} 有 %2 个值：用 [k] 取第几个，或 min / max / sum / avg / count 汇总</source>
            <translation>{%1} has %2 values: use [k] to take the k-th one, or aggregate with min / max / sum / avg / count</translation>
        </message>
        <message>
            <source>{%1} 的值%2</source>
            <translation>The value of {%1} %2</translation>
        </message>
        <message>
            <source>「%1」两边要是真假</source>
            <translation>Both sides of "%1" must be true/false</translation>
        </message>
        <message>
            <source>只有引用的值能用下标 [k]</source>
            <translation>Only reference values can be indexed with [k]</translation>
        </message>
        <message>
            <source>下标要是 1 起的整数</source>
            <translation>The index must be an integer starting at 1</translation>
        </message>
        <message>
            <source>下标 %1 超出（只有 %2 个值）</source>
            <translation>Index %1 is out of range (only %2 available)</translation>
        </message>
        <message>
            <source>「%1」两边要是同一种（数 / 真假 / 文字）</source>
            <translation>Both sides of "%1" must be of the same type (number, true/false or text)</translation>
        </message>
        <message>
            <source>「%1」两边要是数</source>
            <translation>Both sides of "%1" must be numbers</translation>
        </message>
        <message>
            <source>除数为 0</source>
            <translation>Division by 0</translation>
        </message>
        <message>
            <source>除数为 0（取余）</source>
            <translation>Division by 0 (modulo)</translation>
        </message>
        <message>
            <source>内部错误：未知运算</source>
            <translation>Internal error: unknown operation</translation>
        </message>
        <message>
            <source>「%1」的结果不是有限数</source>
            <translation>The result of "%1" is not a finite number</translation>
        </message>
        <message>
            <source>%1 只收数</source>
            <translation>%1 accepts only numbers</translation>
        </message>
        <message>
            <source>%1 没有值可算（列表是空的）</source>
            <translation>%1 has no values to work on (the list is empty)</translation>
        </message>
        <message>
            <source>%1 要数</source>
            <translation>%1 needs a number</translation>
        </message>
        <message>
            <source>sqrt 不收负数（%1）</source>
            <translation>sqrt does not accept negative numbers (%1)</translation>
        </message>
        <message>
            <source>round 要数</source>
            <translation>round needs a number</translation>
        </message>
        <message>
            <source>round 的小数位数要是 0–10 的整数</source>
            <translation>The decimal places for round must be an integer from 0 to 10</translation>
        </message>
        <message>
            <source>round 的结果不是有限数</source>
            <translation>The result of round is not a finite number</translation>
        </message>
        <message>
            <source>%1 的结果不是有限数</source>
            <translation>The result of %1 is not a finite number</translation>
        </message>
        <message>
            <source>%1 的两个参数都要是文字</source>
            <translation>Both arguments of %1 must be text</translation>
        </message>
        <message>
            <source>正则写错了：%1</source>
            <translation>Invalid regular expression: %1</translation>
        </message>
        <message>
            <source>内部错误：未知函数</source>
            <translation>Internal error: unknown function</translation>
        </message>
        <message>
            <source>表达式没编译</source>
            <translation>The expression has not been compiled</translation>
        </message>
    </context>
    <context>
        <name>FileFormat</name>
        <message>
            <source>%1的格式版本是 %2，本程序只认到 %3——它是更新版本的 Quartz 存的。请升级程序后再打开（用本程序打开再存盘会丢掉新版本的内容，所以直接拒绝）</source>
            <translation>The %1 has format version %2, but this program only understands up to %3 — it was saved by a newer version of Quartz. Upgrade the program before opening it (opening it with this program and saving it again would lose the newer content, so it is refused outright)</translation>
        </message>
        <message>
            <source>%1 是更新版本的 Quartz 存的（格式版本 %2，本程序只认到 %3），本程序存会丢掉它认不得的内容——请升级程序后再保存</source>
            <translation>%1 was saved by a newer version of Quartz (format version %2; this program only understands up to %3), and saving it with this program would lose the content it does not understand — upgrade the program before saving</translation>
        </message>
    </context>
    <context>
        <name>FindCircleParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × "Measure half-length" (currently %2)</translation>
        </message>
    </context>
    <context>
        <name>FindCircleTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>圆拟合失败（minScore=%1）</source>
            <translation>Circle fit failed (minScore=%1)</translation>
        </message>
    </context>
    <context>
        <name>FindCornerParams</name>
        <message>
            <source>sigma=%1 对边%2 过大：须 ≤ 0.5×该框短轴（当前短轴 %3）</source>
            <translation>sigma=%1 is too large for edge %2: it must be ≤ 0.5 × the short axis of that box (currently %3)</translation>
        </message>
        <message>
            <source>边%1 区域的半长必须为正（当前 len1=%2、len2=%3）</source>
            <translation>The half-lengths of "Edge %1 region" must be positive (currently len1=%2, len2=%3)</translation>
        </message>
        <message>
            <source>两个搜索框几乎平行（夹角 %1°）：平行的边没有交点，检查是不是把两个框摆在了同一条边上</source>
            <translation>The two search boxes are almost parallel (angle %1°): parallel edges have no intersection; check whether both boxes were placed on the same edge</translation>
        </message>
    </context>
    <context>
        <name>FindCornerTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>%1（minScore=%2）：检查搜索框是否罩住了边、阈值是否过高</source>
            <translation>%1 (minScore=%2): check that the search boxes cover the edges and that "Min edge amplitude" is not too high</translation>
        </message>
        <message>
            <source>两条边都没拟合出来</source>
            <translation>Neither edge could be fitted</translation>
        </message>
        <message>
            <source>边1 没拟合出来</source>
            <translation>Edge 1 could not be fitted</translation>
        </message>
        <message>
            <source>边2 没拟合出来</source>
            <translation>Edge 2 could not be fitted</translation>
        </message>
        <message>
            <source>量到的两条边平行，没有交点：顶点可能被磨平，或两个框摆到了同一条边上</source>
            <translation>The two measured edges are parallel and have no intersection: the corner may be worn flat, or both boxes are on the same edge</translation>
        </message>
    </context>
    <context>
        <name>FindEllipseParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × "Measure half-length" (currently %2)</translation>
        </message>
        <message>
            <source>椭圆半轴必须为正（当前 len1=%1、len2=%2）</source>
            <translation>The ellipse semi-axes must be positive (currently len1=%1, len2=%2)</translation>
        </message>
        <message>
            <source>长半轴须不小于短半轴（当前 len1=%1 &lt; len2=%2）：填反了拟合角度会差 90°</source>
            <translation>The semi-major axis must not be smaller than the semi-minor axis (currently len1=%1 &lt; len2=%2): if they are swapped, the fitted angle is off by 90°</translation>
        </message>
    </context>
    <context>
        <name>FindEllipseTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>期望椭圆中心 (%1, %2) 被基准推出图外</source>
            <translation>The expected ellipse center (%1, %2) was pushed outside the image by the base</translation>
        </message>
        <message>
            <source>椭圆拟合失败（minScore=%1）：点数不足或期望椭圆离真实轮廓太远</source>
            <translation>Ellipse fit failed (minScore=%1): too few points, or the expected ellipse is too far from the actual contour</translation>
        </message>
    </context>
    <context>
        <name>FindRectParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × "Measure half-length" (currently %2)</translation>
        </message>
        <message>
            <source>矩形半边长必须为正（当前 len1=%1、len2=%2）</source>
            <translation>The half side lengths of the rectangle must be positive (currently len1=%1, len2=%2)</translation>
        </message>
        <message>
            <source>量测半长 %1 超过较短边的一半（%2）：扇区会扫到对面那条边，拟合结果会莫名歪掉</source>
            <translation>"Measure half-length" %1 exceeds half the shorter side (%2): the measure regions would reach the opposite edge and skew the fit for no apparent reason</translation>
        </message>
    </context>
    <context>
        <name>FindRectTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>期望矩形中心 (%1, %2) 被基准推出图外</source>
            <translation>The expected rectangle center (%1, %2) was pushed outside the image by the base</translation>
        </message>
        <message>
            <source>矩形拟合失败（minScore=%1）：点数不足或期望矩形离真实边太远</source>
            <translation>Rectangle fit failed (minScore=%1): too few points, or the expected rectangle is too far from the actual edges</translation>
        </message>
    </context>
    <context>
        <name>FitLineParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × the measure half-length (currently %2)</translation>
        </message>
    </context>
    <context>
        <name>FitLineTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>直线拟合失败（minScore=%1）</source>
            <translation>Line fit failed (minScore=%1)</translation>
        </message>
    </context>
    <context>
        <name>FixtureParams</name>
        <message>
            <source>位置来源节点不能为空：填一个输出 row/col 的节点名（找圆、几何运算、形状匹配）</source>
            <translation>"Position source node" cannot be empty: enter the name of a node that outputs row/col (Find Circle, Geometry Calc, Shape Match)</translation>
        </message>
        <message>
            <source>基准来源为「%1」时必须填角度/第二点来源节点</source>
            <translation>When "Base source" is "%1", "Angle / second-point source node" must be filled in</translation>
        </message>
        <message>
            <source>两点来源的两个参考点重合（(%1, %2) 与 (%3, %4)）：方向与距离都没有定义</source>
            <translation>The two reference points of the two-point source coincide ((%1, %2) and (%3, %4)): direction and distance are undefined</translation>
        </message>
        <message>
            <source>角度字段不能为空：拟合直线填 phi，形状匹配填 angle</source>
            <translation>The angle field cannot be empty: enter phi for Fit Line, angle for Shape Match</translation>
        </message>
    </context>
    <context>
        <name>FixtureTool</name>
        <message>
            <source>上游这一帧没量到位姿（%1 的 row/col%2）：基准未发布，下游 ROI 停在参考位置</source>
            <translation>Upstream did not measure a pose in this frame (row/col of %1%2): no base is published, and downstream ROIs stay at the reference position</translation>
        </message>
        <message>
            <source>、%1 的角度/第二点</source>
            <translation>, angle / second point of %1</translation>
        </message>
        <message>
            <source>来料偏位：偏移 %1 px（上限 %2）、旋转 %3°（上限 %4）</source>
            <translation>Part offset: shift %1 px (limit: %2), rotation %3° (limit: %4)</translation>
        </message>
        <message>
            <source>不限</source>
            <translation>Unlimited</translation>
        </message>
    </context>
    <context>
        <name>Flow</name>
        <message>
            <source>nodes[%1]: name 与 type 必填</source>
            <translation>nodes[%1]: name and type are required</translation>
        </message>
        <message>
            <source>edges[%1]: from 与 to 必填</source>
            <translation>edges[%1]: from and to are required</translation>
        </message>
        <message>
            <source>节点名不能为空</source>
            <translation>The node name cannot be empty</translation>
        </message>
        <message>
            <source>节点名重复：%1</source>
            <translation>Duplicate node name: %1</translation>
        </message>
        <message>
            <source>节点 %1 的类型 %2 未登记（插件未加载？）</source>
            <translation>Node %1: type %2 is not registered (plugin not loaded?)</translation>
        </message>
        <message>
            <source>连线 %1 -&gt; %2 引用了不存在的节点</source>
            <translation>Wire %1 -&gt; %2 refers to a node that does not exist</translation>
        </message>
        <message>
            <source>节点 %1 自环</source>
            <translation>Node %1 connects to itself</translation>
        </message>
        <message>
            <source>流程成环，环上节点：%1</source>
            <translation>The flow contains a cycle; nodes on the cycle: %1</translation>
        </message>
    </context>
    <context>
        <name>FlowEngine</name>
        <message>
            <source>节点 %1：无法创建类型 %2</source>
            <translation>Node %1: cannot create type %2</translation>
        </message>
        <message>
            <source>节点 %1 参数无效：%2</source>
            <translation>Node %1: invalid parameters: %2</translation>
        </message>
        <message>
            <source>节点 %1 applyParams 失败：%2</source>
            <translation>Node %1: applyParams failed: %2</translation>
        </message>
        <message>
            <source>本轮只跑「%1」，未运行</source>
            <translation>Not run: this round runs only "%1"</translation>
        </message>
        <message>
            <source>已停用（未运行）</source>
            <translation>Disabled (not run)</translation>
        </message>
        <message>
            <source>判定已停用——停用判定时工位每件判不合格</source>
            <translation>Judge disabled — while a judge is disabled, the station judges every part NG</translation>
        </message>
        <message>
            <source>已中止（停机）</source>
            <translation>Aborted (stop requested)</translation>
        </message>
        <message>
            <source>超时（工位截止时间已过）</source>
            <translation>Timeout (station deadline passed)</translation>
        </message>
        <message>
            <source>不适用：条件源「%1」这一件没运行，不判断</source>
            <translation>Not applicable: condition source "%1" did not run on this part, so the condition is not evaluated</translation>
        </message>
        <message>
            <source>不适用：条件源「%1」这一件没跑成（%2），不判断</source>
            <translation>Not applicable: condition source "%1" did not run successfully on this part (%2), so the condition is not evaluated</translation>
        </message>
        <message>
            <source>读的「%1」这一件不适用（%2）——汇合之后的节点不能读分支里的结果：删掉从分支连来的线，或在每支里各放一个</source>
            <translation>The node read here, "%1", is not applicable on this part (%2) — a node after a join cannot read results from inside a branch: delete the wire coming from the branch, or put a copy of this node in each branch</translation>
        </message>
        <message>
            <source>节点不存在：%1</source>
            <translation>Node does not exist: %1</translation>
        </message>
    </context>
    <context>
        <name>FrameClock</name>
        <message>
            <source>工位 %1 的节拍器已在运行</source>
            <translation>The frame clock of station %1 is already running</translation>
        </message>
        <message>
            <source>工位 %1 的节拍器缺推帧函数</source>
            <translation>The frame clock of station %1 has no frame push function</translation>
        </message>
    </context>
    <context>
        <name>FramePoolPlan</name>
        <message>
            <source>工位帧队列</source>
            <translation>Station frame queues</translation>
        </message>
        <message>
            <source>工位正在跑的那一轮</source>
            <translation>Runs in progress (one per station)</translation>
        </message>
        <message>
            <source>显示节流器每工位最新一条</source>
            <translation>Display throttler (latest per station)</translation>
        </message>
        <message>
            <source>运行画面每工位缓存一条</source>
            <translation>Run view cache (one per station)</translation>
        </message>
        <message>
            <source>网格每工位一格</source>
            <translation>Grid (one cell per station)</translation>
        </message>
        <message>
            <source>桥已投递未消费</source>
            <translation>Bridge (posted, not yet consumed)</translation>
        </message>
        <message>
            <source>编辑器预览条</source>
            <translation>Editor preview strip</translation>
        </message>
        <message>
            <source>节点设置窗口最近一帧</source>
            <translation>Node setup window (latest frame)</translation>
        </message>
        <message>
            <source>显示出口每工位待办槽</source>
            <translation>Display outlet (pending slot per station)</translation>
        </message>
        <message>
            <source>显示出口正在降采样的那一条</source>
            <translation>Display outlet (frame being downsampled)</translation>
        </message>
        <message>
            <source>落盘出口在途（本相机上限）</source>
            <translation>Persistence outlet in flight (limit for this camera)</translation>
        </message>
        <message>
            <source>多帧采集收齐前在手</source>
            <translation>Multi-frame capture (held until the set is complete)</translation>
        </message>
        <message>
            <source>，**硬需求就差 %1 块**</source>
            <translation>, **%1 blocks short of the hard requirement**</translation>
        </message>
        <message>
            <source>，界面预留差 %1 块（能跑，但开界面可能丢帧）</source>
            <translation>, %1 blocks short of the UI reserve (it runs, but frames may be dropped once the UI is open)</translation>
        </message>
        <message>
            <source>%1 = 需求 %2 块（其中硬需求 %3）/ 实配 %4 块%5</source>
            <translation>%1 = %2 blocks required (%3 of them hard) / %4 blocks provisioned%5</translation>
        </message>
    </context>
    <context>
        <name>GeoCalcTool</name>
        <message>
            <source>度量 %1 要求 A 为 %2、B 为 %3，实得 %4/%5</source>
            <translation>Measurement %1 requires A to be %2 and B to be %3, but got %4/%5</translation>
        </message>
        <message>
            <source>元素 B 退化成一点，没有方向</source>
            <translation>Element B has degenerated into a point and has no direction</translation>
        </message>
        <message>
            <source>两个点重合，构不出直线</source>
            <translation>The two points coincide, so no line can be constructed</translation>
        </message>
        <message>
            <source>有一条线退化成一点，没有方向</source>
            <translation>One of the lines has degenerated into a point and has no direction</translation>
        </message>
        <message>
            <source>两条线平行或上游无效，没有交点可平分</source>
            <translation>The two lines are parallel or an upstream input is invalid, so there is no intersection to bisect</translation>
        </message>
        <message>
            <source>两条线反向重合，平分线没有定义</source>
            <translation>The two lines point in exactly opposite directions, so the bisector is undefined</translation>
        </message>
    </context>
    <context>
        <name>GrayTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>HalconAcqCamera</name>
        <message>
            <source>HALCON #%1：%2</source>
            <translation>HALCON #%1: %2</translation>
        </message>
        <message>
            <source>%1（找过 %2 与 PATH 上各目录）</source>
            <translation>%1 (searched %2 and every directory on PATH)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>采集接口 %1 打不开（相机类型 %2，设备 %3）：%4</source>
            <translation>Cannot open acquisition interface %1 (camera type %2, device %3): %4</translation>
        </message>
        <message>
            <source>文件接口读不出第一张图（%1）：%2</source>
            <translation>The File interface cannot read the first image (%1): %2</translation>
        </message>
        <message>
            <source>第一张图读不出尺寸：%1</source>
            <translation>Cannot read the size of the first image: %1</translation>
        </message>
        <message>
            <source>接口 %1 报不出图幅（image_width=%2，image_height=%3）</source>
            <translation>Interface %1 does not report the image size (image_width=%2, image_height=%3)</translation>
        </message>
        <message>
            <source>接口 %1 报不出图幅：%2</source>
            <translation>Interface %1 cannot report the image size: %2</translation>
        </message>
        <message>
            <source>采集接口 %1 没装：%2。通用 GenICam 相机要先装 HALCON 的 GenICamTL 采集接口</source>
            <translation>Acquisition interface %1 is not installed: %2. Generic GenICam cameras need the HALCON GenICamTL acquisition interface installed first</translation>
        </message>
        <message>
            <source>图幅变大了（每帧 %1 字节，池块 %2 字节）：要重建相机</source>
            <translation>The image size has grown (%1 bytes per frame, pool block %2 bytes): the camera must be rebuilt</translation>
        </message>
        <message>
            <source>TriggerMode 只认 On / Off：%1</source>
            <translation>TriggerMode accepts only On / Off: %1</translation>
        </message>
        <message>
            <source>AcquisitionFrameRate 要正数：%1</source>
            <translation>AcquisitionFrameRate must be a positive number: %1</translation>
        </message>
        <message>
            <source>相机没打开</source>
            <translation>The camera is not open</translation>
        </message>
        <message>
            <source>参数 %1 写不进：%2</source>
            <translation>Cannot write parameter %1: %2</translation>
        </message>
        <message>
            <source>参数 %1 读不出：%2</source>
            <translation>Cannot read parameter %1: %2</translation>
        </message>
        <message>
            <source>文件接口没有参数 %1</source>
            <translation>The File interface has no parameter %1</translation>
        </message>
    </context>
    <context>
        <name>ICamera</name>
        <message>
            <source>这台相机不提供参数描述</source>
            <translation>This camera does not provide parameter descriptions</translation>
        </message>
    </context>
    <context>
        <name>ImageMathParams</name>
        <message>
            <source>图像 A 与 图像 B 指向同一个键（%1）：结果恒定，没有意义</source>
            <translation>Image A and Image B point to the same key (%1): the result is constant and meaningless</translation>
        </message>
    </context>
    <context>
        <name>ImageMathTool</name>
        <message>
            <source>没有指定图像 B：本节点要两张图才算得动</source>
            <translation>Image B is not specified: this node needs two images to compute</translation>
        </message>
        <message>
            <source>没有图像 A：%1</source>
            <translation>Image A is missing: %1</translation>
        </message>
        <message>
            <source>没有图像 B：%1</source>
            <translation>Image B is missing: %1</translation>
        </message>
        <message>
            <source>两张图尺寸不同：A 是 %1×%2，B 是 %3×%4。本节点不自动缩放（那会静默改变量测口径）——请先用几何校正把它们对齐</source>
            <translation>The two images differ in size: A is %1×%2, B is %3×%4. This node does not scale automatically (that would silently change the measurement basis) — use a Rectify node to align them first</translation>
        </message>
    </context>
    <context>
        <name>ImageQualityParams</name>
        <message>
            <source>压黑电平 %1 不小于削顶电平 %2：这样每个像素都会同时算进两边</source>
            <translation>Shadow clip level %1 is not below highlight clip level %2: every pixel would then be counted on both sides</translation>
        </message>
    </context>
    <context>
        <name>ImageQualityTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>ImageSourceTool</name>
        <message>
            <source>图片路径未设置：在属性面板「图片路径」里填，或点「浏览…」选</source>
            <translation>The image path is not set: enter it in "Image path" in the property panel, or click "Browse…" to pick one</translation>
        </message>
        <message>
            <source>文件夹不存在：%1</source>
            <translation>Folder does not exist: %1</translation>
        </message>
        <message>
            <source>文件夹没有图片（png/bmp/jpg/tif）：%1</source>
            <translation>The folder has no images (png/bmp/jpg/tif): %1</translation>
        </message>
        <message>
            <source>文件夹列表未就绪（缓存未重扫）：%1</source>
            <translation>Folder list not ready (cache not rescanned): %1</translation>
        </message>
        <message>
            <source>读图失败 %1：%2</source>
            <translation>Failed to read image %1: %2</translation>
        </message>
        <message>
            <source>图片未加载（缓存未重读）：%1</source>
            <translation>Image not loaded (cache not reread): %1</translation>
        </message>
        <message>
            <source>帧序号 %1 超出这一组的 %2 帧（0 起）</source>
            <translation>Frame index %1 is beyond the %2 frames of this group (0-based)</translation>
        </message>
        <message>
            <source>帧序号 %1 只对多帧采集工位有意义：这一帧是单帧（工位没配多帧采集？）</source>
            <translation>Frame index %1 only makes sense on multi-frame capture stations: this frame is a single frame (is the station not set up for multi-frame capture?)</translation>
        </message>
    </context>
    <context>
        <name>ImageTransformParams</name>
        <message>
            <source>四点透视不支持「加权」插值（HALCON 的 projective_trans_image 只有双线性 / 最近邻两档）：透视模式请选双线性；加权只对旋转、缩放两种模式有效</source>
            <translation>Four-point perspective does not support "weighted" interpolation (HALCON's projective_trans_image only has bilinear / nearest neighbor): choose bilinear for perspective mode; weighted only works for the rotate and scale modes</translation>
        </message>
        <message>
            <source>四点透视的第 %1 点与第 %2 点重合了（都在 %3, %4）：四个角必须各不相同，否则拉出来是一片糊</source>
            <translation>Points %1 and %2 of the four-point perspective coincide (both at %3, %4): the four corners must all be different, otherwise the straightened image is just a blur</translation>
        </message>
    </context>
    <context>
        <name>ImageTransformTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>ImageWriter</name>
        <message>
            <source>停机排空超时，放弃未写</source>
            <translation>Timed out draining on shutdown; not written</translation>
        </message>
        <message>
            <source>目标路径为空</source>
            <translation>The target path is empty</translation>
        </message>
        <message>
            <source>不支持的图像格式：%1</source>
            <translation>Unsupported image format: %1</translation>
        </message>
        <message>
            <source>格式 %1 存不了像素类型 %2 的图（bmp / jpeg 只收 8 位，png 只收 8 / 16 位）——改用 tiff</source>
            <translation>Format %1 cannot store images of pixel type %2 (bmp / jpeg take 8-bit only, png takes 8 / 16-bit only) — use tiff instead</translation>
        </message>
        <message>
            <source>目标目录建不出来：%1</source>
            <translation>Cannot create the target folder: %1</translation>
        </message>
        <message>
            <source>写盘失败：%1</source>
            <translation>Writing to disk failed: %1</translation>
        </message>
        <message>
            <source>写盘后改名失败：%1</source>
            <translation>Renaming after writing to disk failed: %1</translation>
        </message>
        <message>
            <source>写盘后文件不存在：%1</source>
            <translation>The file does not exist after writing to disk: %1</translation>
        </message>
    </context>
    <context>
        <name>InstanceRegions</name>
        <message>
            <source>帧平均要攒多帧，逐个会把 N 个当成 N 帧</source>
            <translation>frame averaging accumulates several frames, so per-instance runs would treat N instances as N frames</translation>
        </message>
        <message>
            <source>判定、条件、通信、图像源不逐个跑，它们在逐个检测外面用结果</source>
            <translation>judges, conditions, communication and image sources do not run per instance; they use the results outside the per-instance inspection</translation>
        </message>
        <message>
            <source>它整幅图比单一参考，逐个时其余的都会判 NG</source>
            <translation>it compares the whole image with a single reference, so per instance all the others would be judged NG</translation>
        </message>
        <message>
            <source>它要多张图</source>
            <translation>it needs several images</translation>
        </message>
        <message>
            <source>这种节点没登记能不能逐个跑</source>
            <translation>this node type has not declared whether it can run per instance</translation>
        </message>
        <message>
            <source>『%1』</source>
            <translation>"%1"</translation>
        </message>
        <message>
            <source>本节点</source>
            <translation>this node</translation>
        </message>
        <message>
            <source>逐个检测：%1</source>
            <translation>Per-instance: %1</translation>
        </message>
        <message>
            <source>%3跟着%1逐个的结果，但不能逐个跑（%2）——放到逐个检测外面，或去掉它与%1的联系</source>
            <translation>%3 follows the per-instance results of %1 but cannot run per instance (%2) — move it outside the per-instance inspection, or remove its link to %1</translation>
        </message>
        <message>
            <source>%4不在逐个检测里，却接在逐个的%1后面、又连到逐个的%2前面，排不出先后（%3）——把%4挪到逐个检测后面（去掉它连往%2的那一路）</source>
            <translation>%4 is not in the per-instance inspection (%3), yet it comes after the per-instance %1 and also leads into the per-instance %2, so there is no valid run order — move %4 after the per-instance inspection (remove its path to %2)</translation>
        </message>
        <message>
            <source>%2也开了逐个检测，却在%1的逐个检测里——暂不支持逐个里再逐个，关掉其中一个的「逐个检测」</source>
            <translation>%2 also has per-instance inspection turned on but sits inside the per-instance inspection of %1 — per-instance inside per-instance is not supported yet; turn off "Per-instance inspection" on one of them</translation>
        </message>
        <message>
            <source>%3同时跟着%1和%2逐个跑——一个节点只能跟一个逐个检测，只读其中一个的结果，或关掉另一个的「逐个检测」</source>
            <translation>%3 follows both %1 and %2 per instance — a node can follow only one per-instance inspection: read the results of only one of them, or turn off "Per-instance inspection" on the other</translation>
        </message>
        <message>
            <source>读「%1.%2」，但%4（条件）在%3与逐个检测之间、不逐个判，会按第 1 个定整支——把分流放到逐个检测外面，或改读与个无关的值</source>
            <translation>%4 (a condition) reads "%1.%2", but it sits between %3 and the per-instance inspection and does not judge per instance, so instance #1 decides the whole branch — move the branching outside the per-instance inspection, or read a value that does not depend on the instance</translation>
        </message>
        <message>
            <source>读「%1.image」，而%2在逐个检测里、每个出一张图，外面拿不到——从%2连一根线到%3，它就会跟着逐个跑</source>
            <translation>%3 reads "%1.image", but %2 is inside the per-instance inspection and outputs one image per instance, which cannot be read from outside — connect a wire from %2 to %3, and it will then run per instance too</translation>
        </message>
        <message>
            <source>读「%1」，它在逐个检测里、每个一个值；对外只发工位总结论——改读「判定.ok」或判定的规则值</source>
            <translation>"%1" is read here, but it is inside the per-instance inspection with one value per instance, and only the overall station verdict is sent out — read "Judge.ok" or the rule value of a judge instead</translation>
        </message>
        <message>
            <source>读%1，但%2不在%1后面（没有线从%1连过来），跑的时候%1还没逐个跑完——从%1连一根线到%2</source>
            <translation>%2 reads %1 but is not downstream of %1 (no wire comes from %1), so %1 has not finished its per-instance runs when %2 runs — connect a wire from %1 to %2</translation>
        </message>
        <message>
            <source>开了「逐个检测」，但后面没有节点跟着它的位置量——卡尺、找圆接在它后面就会逐个跑；二级匹配要把「搜索范围」改成「指定区域」</source>
            <translation>"Per-instance inspection" is on, but no node after it measures at its positions — a Caliper or Find Circle connected after it will run per instance; for a second-stage match, change "Search range" to "Specified region"</translation>
        </message>
        <message>
            <source>查找个数是 1，最多只跑一个——料盘上几个就填几个</source>
            <translation>Find count is 1, so at most one instance runs — set it to the number of parts on the tray</translation>
        </message>
        <message>
            <source>查找个数 0 = 找全部，节拍与记录量随个数增加——知道上限就填上</source>
            <translation>Find count 0 = find all; cycle time and record volume grow with the count — if you know the maximum, enter it</translation>
        </message>
        <message>
            <source>编号按「结果顺序」排；现在按分数排，同一个位置每件的编号会变——要编号对得上位置，改成按行或按列</source>
            <translation>numbering follows "Result order", which is currently by score, so the same position gets a different number on each part — to tie numbers to positions, order by row or by column</translation>
        </message>
        <message>
            <source>%1的偏移 / 旋转上限相对一个示教位姿，逐个时从 #2 起会超限——在逐个检测里去掉上限，或把位置修正放到外面</source>
            <translation>%1 has shift / rotation limits relative to one taught pose, so per instance everything from #2 on exceeds them — remove the limits inside the per-instance inspection, or move Position Correction outside it</translation>
        </message>
        <message>
            <source>%2与%1的逐个检测互相接在对方中间，排不出先后——理顺连线，让一个整体排在另一个前面</source>
            <translation>%2 and %1 have per-instance inspections that are each wired into the middle of the other, so there is no valid run order — untangle the wires so that one runs entirely before the other</translation>
        </message>
        <message>
            <source>别的</source>
            <translation>another</translation>
        </message>
    </context>
    <context>
        <name>InstanceRun</name>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>配置错</source>
            <translation>Config error</translation>
        </message>
        <message>
            <source>输入错</source>
            <translation>Bad input</translation>
        </message>
        <message>
            <source>没找到</source>
            <translation>Not found</translation>
        </message>
        <message>
            <source>超时</source>
            <translation>Timeout</translation>
        </message>
        <message>
            <source>停止</source>
            <translation>Stop</translation>
        </message>
        <message>
            <source>超时（工位截止时间已过）</source>
            <translation>Timeout (station deadline passed)</translation>
        </message>
        <message>
            <source>没跑成（%1）</source>
            <translation>Did not run successfully (%1)</translation>
        </message>
        <message>
            <source>；另有 %1 个出错</source>
            <translation>; %1 more with errors</translation>
        </message>
    </context>
    <context>
        <name>IoDevice</name>
        <message>
            <source>IO 设备 %1 没有可用的插件（函数表或句柄为空）</source>
            <translation>IO device %1 has no usable plugin (the function table or handle is null)</translation>
        </message>
        <message>
            <source>IO 设备 %1（%2）打不开：%3</source>
            <translation>Cannot open IO device %1 (%2): %3</translation>
        </message>
        <message>
            <source>IO 设备 %1 没打开，不能%2</source>
            <translation>IO device %1 is not open, so it cannot %2</translation>
        </message>
        <message>
            <source>IO 设备 %1 的插件不支持%2</source>
            <translation>The plugin for IO device %1 cannot %2</translation>
        </message>
        <message>
            <source>IO 设备 %1 %2失败：%3</source>
            <translation>IO device %1 failed to %2: %3</translation>
        </message>
        <message>
            <source>读输入</source>
            <translation>read input</translation>
        </message>
        <message>
            <source>写输出</source>
            <translation>write output</translation>
        </message>
        <message>
            <source>读输出</source>
            <translation>read output</translation>
        </message>
        <message>
            <source>打脉冲</source>
            <translation>pulse output</translation>
        </message>
        <message>
            <source>设光源亮度</source>
            <translation>set light level</translation>
        </message>
        <message>
            <source>读光源亮度</source>
            <translation>read light level</translation>
        </message>
        <message>
            <source>频闪</source>
            <translation>strobe</translation>
        </message>
    </context>
    <context>
        <name>JudgeTool</name>
        <message>
            <source>%1（本件 %2 个）</source>
            <translation>%1 (%2 values for this part)</translation>
        </message>
        <message>
            <source>「%1」%2 个里第 %3 个没量到（或不是数）</source>
            <translation>Value %3 of %2 in "%1" was not measured (or is not a number)</translation>
        </message>
        <message>
            <source>「%1」这一件一个值都没有（没找到 / 没量到）——「一个都没有才合格」的缺陷请用那个节点自带的判定项</source>
            <translation>"%1" has no value at all for this part (nothing found / measured) — for defects that are OK only when there are none, use the check items built into that node</translation>
        </message>
        <message>
            <source>「%1」%2 个里第 %3 个 %4，超上限 %5</source>
            <translation>Value %3 of %2 in "%1" is %4, above the upper limit %5</translation>
        </message>
        <message>
            <source>「%1」%2 个里第 %3 个 %4，低于下限 %5</source>
            <translation>Value %3 of %2 in "%1" is %4, below the lower limit %5</translation>
        </message>
        <message>
            <source>规则%1「%2」：%3</source>
            <translation>Rule %1 "%2": %3</translation>
        </message>
        <message>
            <source>缺字段：%1</source>
            <translation>Missing fields: %1</translation>
        </message>
        <message>
            <source>多值字段：%1——规则只比一个数，改读单值字段（只是排第 1 的）</source>
            <translation>Multi-value fields: %1 — a rule compares only one number; read the single-value field instead (only the first one)</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>逐个检测的「%1」一个都没找到，没有可判的项</source>
            <translation>Per-instance inspection found nothing in "%1", so there is nothing to judge</translation>
        </message>
        <message>
            <source>」「</source>
            <translation>", "</translation>
        </message>
        <message>
            <source>点名的节点这一件都不适用（条件没放行），没有可判的项</source>
            <translation>None of the named nodes apply to this part (their condition did not let it through), so there is nothing to judge</translation>
        </message>
    </context>
    <context>
        <name>KeyencePcLink</name>
        <message>
            <source>PC-Link 错误应答 %1</source>
            <translation>PC-Link error response %1</translation>
        </message>
        <message>
            <source>PC-Link 读应答为空</source>
            <translation>PC-Link read response is empty</translation>
        </message>
        <message>
            <source>PC-Link 读应答点数 %1，请求的是 %2</source>
            <translation>PC-Link read response has %1 values, but %2 were requested</translation>
        </message>
        <message>
            <source>PC-Link 读应答含非法数值：%1</source>
            <translation>PC-Link read response contains an invalid value: %1</translation>
        </message>
        <message>
            <source>PC-Link 写应答不是 OK：%1</source>
            <translation>PC-Link write response is not OK: %1</translation>
        </message>
    </context>
    <context>
        <name>KeyencePcLinkBv</name>
        <message>
            <source>PC-Link(BV) 错误应答 %1</source>
            <translation>PC-Link(BV) error response %1</translation>
        </message>
        <message>
            <source>PC-Link(BV) 读应答为空</source>
            <translation>PC-Link(BV) read response is empty</translation>
        </message>
        <message>
            <source>PC-Link(BV) 读应答点数 %1，请求的是 %2</source>
            <translation>PC-Link(BV) read response has %1 values, but %2 were requested</translation>
        </message>
        <message>
            <source>PC-Link(BV) 读应答含非法十六进制字：%1（应为 4 位十六进制）</source>
            <translation>PC-Link(BV) read response contains an invalid hex word: %1 (expected 4 hex digits)</translation>
        </message>
        <message>
            <source>PC-Link(BV) 写应答不是 OK：%1</source>
            <translation>PC-Link(BV) write response is not OK: %1</translation>
        </message>
    </context>
    <context>
        <name>LinkConfig</name>
        <message>
            <source>link.%1 应为数字</source>
            <translation>link.%1 must be a number</translation>
        </message>
        <message>
            <source>link.%1 必须为正数，当前 %2</source>
            <translation>link.%1 must be positive (currently %2)</translation>
        </message>
        <message>
            <source>%1 的端口应为数字</source>
            <translation>%1: the port must be a number</translation>
        </message>
        <message>
            <source>%1 的端口越界：%2（应在 1..65535）</source>
            <translation>%1: port %2 is out of range (must be within 1..65535)</translation>
        </message>
        <message>
            <source>输出指针为空</source>
            <translation>Output pointer is null</translation>
        </message>
        <message>
            <source>link.role 应为字符串</source>
            <translation>link.role must be a string</translation>
        </message>
        <message>
            <source>link.role 只认 standalone / master / slave，当前是「%1」</source>
            <translation>link.role accepts only standalone / master / slave (currently "%1")</translation>
        </message>
        <message>
            <source>link.password 应为字符串</source>
            <translation>link.password must be a string</translation>
        </message>
        <message>
            <source>link.slaves 应为数组</source>
            <translation>link.slaves must be an array</translation>
        </message>
        <message>
            <source>link.slaves[%1] 应为对象</source>
            <translation>link.slaves[%1] must be an object</translation>
        </message>
        <message>
            <source>link.slaves[%1] 缺 name</source>
            <translation>link.slaves[%1] is missing name</translation>
        </message>
        <message>
            <source>link.slaves 里从机名重复：%1</source>
            <translation>Duplicate slave name in link.slaves: %1</translation>
        </message>
        <message>
            <source>从机 %1 缺 host</source>
            <translation>Slave %1 is missing host</translation>
        </message>
        <message>
            <source>从机 %1</source>
            <translation>Slave %1</translation>
        </message>
        <message>
            <source>link.partSource 应为对象</source>
            <translation>link.partSource must be an object</translation>
        </message>
        <message>
            <source>link.partSource.type=counter 尚未实现（用户 2026-09-14 选定 PLC 件号寄存器）</source>
            <translation>link.partSource.type=counter is not implemented yet (the user chose the PLC part-number register on 2026-09-14)</translation>
        </message>
        <message>
            <source>link.partSource.type 只认 none / plc，当前是「%1」</source>
            <translation>link.partSource.type accepts only none / plc (currently "%1")</translation>
        </message>
        <message>
            <source>link.partSource 缺 channel</source>
            <translation>link.partSource is missing channel</translation>
        </message>
        <message>
            <source>link.partSource 缺 address（或不是数字）</source>
            <translation>link.partSource is missing address (or it is not a number)</translation>
        </message>
        <message>
            <source>link.partSource.address 不能为负</source>
            <translation>link.partSource.address cannot be negative</translation>
        </message>
        <message>
            <source>link.partSource.words 应为数字</source>
            <translation>link.partSource.words must be a number</translation>
        </message>
        <message>
            <source>link.partSource.words 只认 1（16 位）或 2（32 位），当前 %1</source>
            <translation>link.partSource.words accepts only 1 (16-bit) or 2 (32-bit); it is currently %1</translation>
        </message>
        <message>
            <source>link.partSource.highWordFirst 应为布尔</source>
            <translation>link.partSource.highWordFirst must be a boolean</translation>
        </message>
        <message>
            <source>link.partSource.idleValue 应为数字</source>
            <translation>link.partSource.idleValue must be a number</translation>
        </message>
        <message>
            <source>link.partSource.idleValue 不能为负</source>
            <translation>link.partSource.idleValue cannot be negative</translation>
        </message>
        <message>
            <source>link.backoffMaxMs（%1）小于 backoffStartMs（%2）</source>
            <translation>link.backoffMaxMs (%1) is less than backoffStartMs (%2)</translation>
        </message>
        <message>
            <source>link.missingIsNg 应为布尔</source>
            <translation>link.missingIsNg must be a boolean</translation>
        </message>
        <message>
            <source>link.stopLineOnError 应为布尔</source>
            <translation>link.stopLineOnError must be a boolean</translation>
        </message>
        <message>
            <source>link.holdOutput 应为对象</source>
            <translation>link.holdOutput must be an object</translation>
        </message>
        <message>
            <source>link.holdOutput 缺 channel</source>
            <translation>link.holdOutput is missing channel</translation>
        </message>
        <message>
            <source>link.holdOutput 缺 address（或不是数字）</source>
            <translation>link.holdOutput is missing address (or it is not a number)</translation>
        </message>
        <message>
            <source>link.holdOutput.address 不能为负</source>
            <translation>link.holdOutput.address cannot be negative</translation>
        </message>
        <message>
            <source>link.holdOutput.%1 应为数字</source>
            <translation>link.holdOutput.%1 must be a number</translation>
        </message>
        <message>
            <source>link.holdOutput.%1 要在 0..65535 之间，当前 %2</source>
            <translation>link.holdOutput.%1 must be within 0..65535 (currently %2)</translation>
        </message>
        <message>
            <source>link.holdOutput 的 holdValue 与 runValue 相同（%1），PLC 分不出停与行</source>
            <translation>link.holdOutput has the same holdValue and runValue (%1), so the PLC cannot tell stop from run</translation>
        </message>
        <message>
            <source>算子 %1：从机没有装</source>
            <translation>Tool %1: not installed on the slave</translation>
        </message>
        <message>
            <source>键 %1 只有主机有</source>
            <translation>key %1 exists only on the master</translation>
        </message>
        <message>
            <source>键 %1 主机 %2、从机 %3</source>
            <translation>key %1 differs: master %2, slave %3</translation>
        </message>
        <message>
            <source>键 %1 只有从机有</source>
            <translation>key %1 exists only on the slave</translation>
        </message>
        <message>
            <source>算子 %1：%2</source>
            <translation>Tool %1: %2</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>。</source>
            <translation>. </translation>
        </message>
        <message>
            <source>工位 %1 的流程 JSON 解不开：%2</source>
            <translation>Cannot parse the flow JSON of station %1: %2</translation>
        </message>
        <message>
            <source>工位 %1 的节点「%2」用了算子 %3，而它只许主机用（架构文档 §8.2：PLC 是主机全线唯一出口，从机不碰 PLC）</source>
            <translation>Node "%2" of station %1 uses tool %3, which only the master may use (architecture doc §8.2: the master is the only link to the PLC for the whole line; slaves never touch the PLC)</translation>
        </message>
    </context>
    <context>
        <name>LinkMessage</name>
        <message>
            <source>载荷为空</source>
            <translation>The payload is empty</translation>
        </message>
        <message>
            <source>JSON 解析失败（偏移 %1）：%2</source>
            <translation>JSON parse error (offset %1): %2</translation>
        </message>
        <message>
            <source>JSON 顶层不是对象</source>
            <translation>The JSON top level is not an object</translation>
        </message>
        <message>
            <source>缺少字段 %1</source>
            <translation>Missing field %1</translation>
        </message>
        <message>
            <source>字段 %1 应为字符串</source>
            <translation>Field %1 must be a string</translation>
        </message>
        <message>
            <source>字段 %1 应为数字</source>
            <translation>Field %1 must be a number</translation>
        </message>
        <message>
            <source>字段 %1 应为布尔</source>
            <translation>Field %1 must be a boolean</translation>
        </message>
        <message>
            <source>输出指针为空</source>
            <translation>Output pointer is null</translation>
        </message>
        <message>
            <source>字段 tools 应为数组</source>
            <translation>Field tools must be an array</translation>
        </message>
        <message>
            <source>字段 toolSpecs 应为对象</source>
            <translation>Field toolSpecs must be an object</translation>
        </message>
        <message>
            <source>toolSpecs.%1 应为对象</source>
            <translation>toolSpecs.%1 must be an object</translation>
        </message>
        <message>
            <source>toolSpecs.%1.%2 应为字符串</source>
            <translation>toolSpecs.%1.%2 must be a string</translation>
        </message>
        <message>
            <source>协议版本不一致：本机 %1，对端 %2</source>
            <translation>Protocol version mismatch: local %1, peer %2</translation>
        </message>
        <message>
            <source>软件版本不一致：本机 %1，对端 %2</source>
            <translation>Software version mismatch: local %1, peer %2</translation>
        </message>
        <message>
            <source>HALCON 版本不一致：本机 %1，对端 %2（同一张图可能算出不同的数）</source>
            <translation>HALCON version mismatch: local %1, peer %2 (the same image may give different numbers)</translation>
        </message>
        <message>
            <source>握手口令不匹配（本机%1，对端%2）</source>
            <translation>Handshake password mismatch (local: %1, peer: %2)</translation>
        </message>
        <message>
            <source>未配置</source>
            <translation>not configured</translation>
        </message>
        <message>
            <source>已配置</source>
            <translation>configured</translation>
        </message>
        <message>
            <source>参数值为空</source>
            <translation>The parameter value is empty</translation>
        </message>
        <message>
            <source>参数值不是合法 JSON（偏移 %1）：%2</source>
            <translation>The parameter value is not valid JSON (offset %1): %2</translation>
        </message>
        <message>
            <source>参数值应当只有一个</source>
            <translation>The parameter value must be a single value</translation>
        </message>
        <message>
            <source>参数值为 null</source>
            <translation>The parameter value is null</translation>
        </message>
        <message>
            <source>载荷不足以容纳定长头</source>
            <translation>The payload is too short for the fixed-length header</translation>
        </message>
        <message>
            <source>分片长度对不上：头里写的是 %1 字节（站名 %2 + 像素 %3），实收 %4</source>
            <translation>Image chunk length mismatch: the header says %1 bytes (station name %2 + pixels %3), but %4 were received</translation>
        </message>
    </context>
    <context>
        <name>LinkWorker</name>
        <message>
            <source>链路 %1 未启动</source>
            <translation>Link %1 has not been started</translation>
        </message>
        <message>
            <source>链路 %1 待发队列已满（%2 条）</source>
            <translation>Link %1 send queue is full (%2 messages)</translation>
        </message>
    </context>
    <context>
        <name>LocalExecutor</name>
        <message>
            <source>工位 %1 没有接流程应用回调，本机换流程要经组合根重装配</source>
            <translation>Station %1 has no flow-apply callback registered; switching flows on this machine requires reassembly through the composition root</translation>
        </message>
        <message>
            <source>工位 %1 没有运行</source>
            <translation>Station %1 is not running</translation>
        </message>
        <message>
            <source>工位 %1 拒绝软触发（非软触发模式、上一次触发仍在等帧、或相机未发出）</source>
            <translation>Station %1 rejected the software trigger (not in software-trigger mode, the previous trigger is still waiting for its frame, or the camera did not fire)</translation>
        </message>
    </context>
    <context>
        <name>MasterChannel</name>
        <message>
            <source>通道 %1 链路未连接（重连中，已重试 %2 次）</source>
            <translation>Channel %1 link is not connected (reconnecting, retries so far: %2)</translation>
        </message>
        <message>
            <source>读应答超时（%1 ms，已收 %2 字节）</source>
            <translation>Timed out reading the response (%1 ms, %2 bytes received)</translation>
        </message>
        <message>
            <source>协议 %1 报出的帧长 %2 超过已收 %3 字节</source>
            <translation>Protocol %1 reported a frame length of %2, more than the %3 bytes received</translation>
        </message>
        <message>
            <source>通道 %1 上次停止时工作线程被强制终止（传输句柄可能还占着），需重启进程</source>
            <translation>Channel %1: its worker thread was forcibly terminated when it last stopped (the transport handle may still be held); restart the process</translation>
        </message>
        <message>
            <source>通道 %1 已停止过，不能重复启动</source>
            <translation>Channel %1 has already been stopped and cannot be started again</translation>
        </message>
        <message>
            <source>通道 %1 工作线程启动失败</source>
            <translation>Channel %1 worker thread failed to start</translation>
        </message>
        <message>
            <source>通道 %1 未运行</source>
            <translation>Channel %1 is not running</translation>
        </message>
        <message>
            <source>通道 %1 未运行或正在停止</source>
            <translation>Channel %1 is not running or is stopping</translation>
        </message>
        <message>
            <source>通道 %1 请求超时（等待 %2 ms 无应答，通道线程未在时限内回话）</source>
            <translation>Channel %1 request timed out (no reply within %2 ms; the channel thread did not answer in time)</translation>
        </message>
        <message>
            <source>协议 %1 无法编码写请求（地址 %2 数量 %3）</source>
            <translation>Protocol %1 cannot encode the write request (address %2, count %3)</translation>
        </message>
        <message>
            <source>协议 %1 无法编码读请求（地址 %2 数量 %3）</source>
            <translation>Protocol %1 cannot encode the read request (address %2, count %3)</translation>
        </message>
        <message>
            <source>读取数量必须为正，收到 %1</source>
            <translation>The read count must be positive, got %1</translation>
        </message>
    </context>
    <context>
        <name>MitsubishiMc3e</name>
        <message>
            <source>MC 3E 应答过短：%1 字节</source>
            <translation>MC 3E response too short: %1 bytes</translation>
        </message>
        <message>
            <source>MC 3E 应答数据长 %1，至少要 2（结束代码）</source>
            <translation>MC 3E response data length is %1; it must be at least 2 (end code)</translation>
        </message>
        <message>
            <source>MC 3E 应答不完整：声明 %1 字节，实收 %2</source>
            <translation>MC 3E response incomplete: %1 bytes declared, %2 received</translation>
        </message>
        <message>
            <source>MC 3E 结束代码 0x%1</source>
            <translation>MC 3E end code 0x%1</translation>
        </message>
        <message>
            <source>MC 3E 读应答数据 %1 字节，按 %2 个字应为 %3</source>
            <translation>MC 3E read response has %1 data bytes; for %2 words it should be %3</translation>
        </message>
    </context>
    <context>
        <name>ModbusRtu</name>
        <message>
            <source>Modbus RTU 帧过短：%1 字节</source>
            <translation>Modbus RTU frame too short: %1 bytes</translation>
        </message>
        <message>
            <source>Modbus RTU 校验错：收到 0x%1，算出 0x%2</source>
            <translation>Modbus RTU CRC error: received 0x%1, computed 0x%2</translation>
        </message>
        <message>
            <source>Modbus RTU 应答过短</source>
            <translation>Modbus RTU response too short</translation>
        </message>
        <message>
            <source>Modbus RTU 应答来自从站 %1，本通道问的是 %2</source>
            <translation>Modbus RTU response came from slave %1, but this channel queried slave %2</translation>
        </message>
        <message>
            <source>Modbus RTU 异常应答：功能码 0x%1，异常码 %2（%3）</source>
            <translation>Modbus RTU exception response: function code 0x%1, exception code %2 (%3)</translation>
        </message>
        <message>
            <source>Modbus RTU 应答功能码 0x%1，期望 0x03</source>
            <translation>Modbus RTU response function code 0x%1, expected 0x03</translation>
        </message>
        <message>
            <source>Modbus RTU 读应答缺字节数字段</source>
            <translation>Modbus RTU read response is missing the byte count field</translation>
        </message>
        <message>
            <source>Modbus RTU 读应答字节数 %1，按 %2 个字应为 %3</source>
            <translation>Modbus RTU read response byte count is %1; for %2 words it should be %3</translation>
        </message>
        <message>
            <source>Modbus RTU 读应答数据段不完整</source>
            <translation>Modbus RTU read response data is incomplete</translation>
        </message>
        <message>
            <source>Modbus RTU 写应答功能码 0x%1，期望 0x06 或 0x10</source>
            <translation>Modbus RTU write response function code 0x%1, expected 0x06 or 0x10</translation>
        </message>
    </context>
    <context>
        <name>ModbusTcp</name>
        <message>
            <source>Modbus 帧过短：%1 字节，至少要 %2</source>
            <translation>Modbus frame too short: %1 bytes; at least %2 needed</translation>
        </message>
        <message>
            <source>Modbus MBAP 长度字段为 %1，至少要 1（单元号）</source>
            <translation>Modbus MBAP length field is %1; it must be at least 1 (unit ID)</translation>
        </message>
        <message>
            <source>Modbus 帧不完整：声明 %1 字节，实收 %2</source>
            <translation>Modbus frame incomplete: %1 bytes declared, %2 received</translation>
        </message>
        <message>
            <source>非法功能码</source>
            <translation>illegal function</translation>
        </message>
        <message>
            <source>非法数据地址</source>
            <translation>illegal data address</translation>
        </message>
        <message>
            <source>非法数据值</source>
            <translation>illegal data value</translation>
        </message>
        <message>
            <source>从站设备故障</source>
            <translation>slave device failure</translation>
        </message>
        <message>
            <source>未知异常码</source>
            <translation>unknown exception code</translation>
        </message>
        <message>
            <source>Modbus 应答没有 PDU</source>
            <translation>Modbus response has no PDU</translation>
        </message>
        <message>
            <source>Modbus 异常应答：功能码 0x%1，异常码 %2（%3）</source>
            <translation>Modbus exception response: function code 0x%1, exception code %2 (%3)</translation>
        </message>
        <message>
            <source>Modbus 应答功能码 0x%1，期望 0x03</source>
            <translation>Modbus response function code 0x%1, expected 0x03</translation>
        </message>
        <message>
            <source>Modbus 读应答缺字节数字段</source>
            <translation>Modbus read response is missing the byte count field</translation>
        </message>
        <message>
            <source>Modbus 读应答字节数 %1，按 %2 个字应为 %3</source>
            <translation>Modbus read response byte count is %1; for %2 words it should be %3</translation>
        </message>
        <message>
            <source>Modbus 读应答数据段不完整</source>
            <translation>Modbus read response data is incomplete</translation>
        </message>
        <message>
            <source>Modbus 写应答功能码 0x%1，期望 0x06 或 0x10</source>
            <translation>Modbus write response function code 0x%1, expected 0x06 or 0x10</translation>
        </message>
    </context>
    <context>
        <name>NccMatchParams</name>
        <message>
            <source>模型区域太小（%1×%2）：至少 8×8 才建得起金字塔</source>
            <translation>Model region too small (%1×%2): at least 8×8 is needed to build the pyramid</translation>
        </message>
    </context>
    <context>
        <name>NccMatchTool</name>
        <message>
            <source>refImage 为空，无法训练</source>
            <translation>refImage is empty; cannot train</translation>
        </message>
        <message>
            <source>训练失败：%1</source>
            <translation>Training failed: %1</translation>
        </message>
        <message>
            <source>写模型文件失败：%1</source>
            <translation>Failed to write model file: %1</translation>
        </message>
        <message>
            <source>写模型元数据失败：%1</source>
            <translation>Failed to write model metadata: %1</translation>
        </message>
        <message>
            <source>提交模型文件失败：%1</source>
            <translation>Failed to commit model file: %1</translation>
        </message>
        <message>
            <source>模型文件不存在：%1</source>
            <translation>Model file does not exist: %1</translation>
        </message>
        <message>
            <source>读不了元数据：%1</source>
            <translation>Cannot read metadata: %1</translation>
        </message>
        <message>
            <source>读模型失败：%1</source>
            <translation>Failed to read model: %1</translation>
        </message>
        <message>
            <source>trainRequest 递增了但 refImage 为空，无法训练</source>
            <translation>trainRequest was incremented but refImage is empty; cannot train</translation>
        </message>
        <message>
            <source>未训练：模型区域/建模参数已改而没有参考图可重训——请填 refImage 或递增 trainRequest 重训</source>
            <translation>Not trained: the model region / model parameters were changed and there is no reference image to retrain from — set refImage or increment trainRequest to retrain</translation>
        </message>
        <message>
            <source>未训练：没有模型文件也没有参考图</source>
            <translation>Not trained: no model file and no reference image</translation>
        </message>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>搜索区域在图外或为空：请检查「搜索区域」是否画在图上、上游基准是否把它推出了图</source>
            <translation>The search region is outside the image or empty: check that "Search region" is drawn on the image and that the upstream base has not pushed it off the image</translation>
        </message>
        <message>
            <source>超时（%1 ms）——按代价排：角度范围过大（现 %2°），其次金字塔层数过少，再次搜索区过大</source>
            <translation>Timeout (%1 ms) — causes ranked by cost: angle extent too large (now %2°), then too few pyramid levels, then search region too large</translation>
        </message>
        <message>
            <source>穴位容差 %1 大于相邻穴间距的一半，按 %2 算</source>
            <translation>Cavity tolerance %1 is more than half the spacing between neighboring cavities; %2 is used instead</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>NodeRefCheck</name>
        <message>
            <source>（只读 1 个值时改读「%1.value」）</source>
            <translation> (if it reads only 1 value, read "%1.value" instead)</translation>
        </message>
        <message>
            <source>「%1」一轮有多个值（找到几个就几个），规则只比一个数——把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大，或读对应的单值字段（只是排第 1 的）%2</source>
            <translation>"%1" has several values per round (as many as are found), but a rule compares only one number — set this rule's "Multi-value mode" to All within limits / Take min / Take max, or read the matching single-value field (only the first one)%2</translation>
        </message>
        <message>
            <source>「%1」一轮有多个值，PLC 一行只写一个——改填单值字段（只是排第 1 的）%2；逐个写出暂不支持</source>
            <translation>"%1" has several values per round, but one PLC row writes only one value — use the single-value field instead (only the first one)%2; writing them out one by one is not supported yet</translation>
        </message>
        <message>
            <source>「%1」一轮有多个值，这里只接一个值——改填单值字段%2</source>
            <translation>"%1" has several values per round, but only one value is accepted here — use the single-value field instead%2</translation>
        </message>
        <message>
            <source>「%1」在本节点之后才跑（它在本节点下游），这一轮读不到它的值</source>
            <translation>"%1" runs after this node (it is downstream of this node), so its value cannot be read in this round</translation>
        </message>
        <message>
            <source>「%1」与本节点没有连线，按名字排序它排在本节点之后，这一轮读不到它的值——请连一根线</source>
            <translation>"%1" has no wire to this node and comes after it in name order, so its value cannot be read in this round — connect a wire</translation>
        </message>
        <message>
            <source>「%1」与本节点没有连线，只是按名字排序碰巧先跑，改名可能翻转——请连一根线</source>
            <translation>"%1" has no wire to this node and only runs first because of name order; renaming may reverse that — connect a wire</translation>
        </message>
        <message>
            <source>「%1」不是图像，这里读不到输入图</source>
            <translation>"%1" is not an image, so no input image can be read here</translation>
        </message>
        <message>
            <source>「%1」是图像 / 坐标系，这里要的是数值</source>
            <translation>"%1" is an image / coordinate frame, but a number is needed here</translation>
        </message>
        <message>
            <source>「%1」是文本，内容不是数字时这一项每件都不合格</source>
            <translation>"%1" is text; whenever its content is not a number, this item is NG on every part</translation>
        </message>
        <message>
            <source>「%1」的每个值不是数（检查项 / 叠加 / 文字 / 位姿），多值取法只比数</source>
            <translation>The values of "%1" are not numbers (check items / overlays / text / poses); "Multi-value mode" only compares numbers</translation>
        </message>
        <message>
            <source>模板里的「{%1}」是图像 / 坐标系，发不出去</source>
            <translation>"{%1}" in the template is an image / coordinate frame and cannot be sent</translation>
        </message>
        <message>
            <source>模板里的「{%1}」一轮有多个值，模板里只能放一个值的字段——改填单值字段（只是排第 1 的）；逐个发出暂不支持</source>
            <translation>"{%1}" in the template has several values per round, but a template can only hold single-value fields — use the single-value field instead (only the first one); sending them out one by one is not supported yet</translation>
        </message>
        <message>
            <source>「%1」是图像 / 坐标系，%2判不了</source>
            <translation>"%1" is an image / coordinate frame, which %2 cannot evaluate</translation>
        </message>
        <message>
            <source>计算规则</source>
            <translation>a calculation rule</translation>
        </message>
        <message>
            <source>条件</source>
            <translation>Condition</translation>
        </message>
        <message>
            <source>「%1」的每个值是检查项 / 叠加 / 位姿这类结构，计算规则用不了（要数、文字或真假）</source>
            <translation>Each value of "%1" is a structure such as a check item / overlay / pose, which calculation rules cannot use (they need numbers, text or true/false)</translation>
        </message>
        <message>
            <source>「%1」的每个值是检查项 / 叠加 / 位姿这类结构，条件比不了（取出来是空的，这一支永远不走）</source>
            <translation>Each value of "%1" is a structure such as a check item / overlay / pose, which the condition cannot compare (it reads as empty, so this branch never runs)</translation>
        </message>
        <message>
            <source>「%1」必须填</source>
            <translation>"%1" is required</translation>
        </message>
        <message>
            <source>「%1」（%2）没有输出字段「%3」</source>
            <translation>"%1" (%2) has no output field "%3"</translation>
        </message>
        <message>
            <source>「%1」是文字，这里要一个数（运行时文字一律当接线错误）</source>
            <translation>"%1" is text, but a number is needed here (at run time, text is always treated as a wiring error)</translation>
        </message>
        <message>
            <source>（本节点已停用，不影响这一轮）</source>
            <translation> (this node is disabled, so this does not affect this round)</translation>
        </message>
        <message>
            <source>「%1」空着，运行时每帧都没有输入图——请连线，或在下拉里选</source>
            <translation>"%1" is empty, so there is no input image on any frame at run time — connect a wire, or choose one from the drop-down</translation>
        </message>
        <message>
            <source>「%1」只有空白，运行时对不上任何图——请连线，或在下拉里选</source>
            <translation>"%1" contains only whitespace and matches no image at run time — connect a wire, or choose one from the drop-down</translation>
        </message>
        <message>
            <source>只填了空白，运行时会当成一个空节点名、每件都不合格——清空它（= 全部上游），或填节点名</source>
            <translation>Only whitespace was entered; at run time it counts as an empty node name and every part is NG — clear it (= all upstream nodes), or enter node names</translation>
        </message>
        <message>
            <source>规则 %1 只填了右侧，左侧空着每件都判不合格——左侧填「节点.字段」（右侧可空：空 = 拿左字段直接比上下限）</source>
            <translation>Rule %1 has only the right side filled; with the left side empty every part is judged NG — fill the left side with "node.field" (the right side may be empty: empty = compare the left field directly against the limits)</translation>
        </message>
        <message>
            <source>「%1」首尾有空白，运行时对不上——删掉空白</source>
            <translation>"%1" has leading or trailing whitespace and will not match at run time — remove the whitespace</translation>
        </message>
        <message>
            <source>填的是数字「%1」：规则两侧都要填「节点.字段」，常数请填在上下限里</source>
            <translation>A number "%1" was entered: both sides of a rule take "node.field"; put constants in the limits</translation>
        </message>
        <message>
            <source>「%1」不是「节点.字段」的写法</source>
            <translation>"%1" is not in the form "node.field"</translation>
        </message>
        <message>
            <source>「%1」里有逗号：这里只能填一张图「节点.image」（多张图只有景深融合 / 光度立体收）</source>
            <translation>"%1" contains a comma: only one image ("node.image") can go here (only Focus Stacking / Photometric Stereo take several images)</translation>
        </message>
        <message>
            <source>模板里有空的占位符「{}」，运行时查不到任何字段——删掉它，或填「节点.字段」</source>
            <translation>The template has an empty placeholder "{}", which finds no field at run time — delete it, or fill in "node.field"</translation>
        </message>
        <message>
            <source>模板里的「{%1}」既不是内建占位符（station / seq / partNo / result），也不是「节点.字段」</source>
            <translation>"{%1}" in the template is neither a built-in placeholder (station / seq / partNo / result) nor "node.field"</translation>
        </message>
        <message>
            <source>「%1」里有只含空白的项（分号之间只有空格），运行时会当成一个空节点名、每件都不合格——删掉多余的分号和空格</source>
            <translation>"%1" has an item that is only whitespace (nothing but spaces between semicolons); at run time it counts as an empty node name and every part is NG — delete the extra semicolons and spaces</translation>
        </message>
        <message>
            <source>规则 %1 两侧都空着，它的值每件都是空的，这条规则每件都判不合格</source>
            <translation>Rule %1 has both sides empty, so its value is empty for every part and this rule judges every part NG</translation>
        </message>
        <message>
            <source>读的是本节点自己，这一轮还没算出这个值</source>
            <translation>This reads this node itself, and the value has not been computed yet in this round</translation>
        </message>
        <message>
            <source>还是缺省的占位值「%1」，流程里没有这个节点——请连线，或在下拉 / 选择器里选</source>
            <translation>It is still the default placeholder "%1", and there is no such node in the flow — connect a wire, or choose one from the drop-down / picker</translation>
        </message>
        <message>
            <source>「%1」不在流程里</source>
            <translation>"%1" is not in the flow</translation>
        </message>
        <message>
            <source>「%1」的类型 %2 未登记（插件未加载？），没法核对它的输出</source>
            <translation>Type %2 of "%1" is not registered (plugin not loaded?), so its outputs cannot be checked</translation>
        </message>
        <message>
            <source>「%1」已停用，它的图转发不下来</source>
            <translation>"%1" is disabled and its image cannot be forwarded</translation>
        </message>
        <message>
            <source>「%1」已停用，这一轮没有它的值</source>
            <translation>"%1" is disabled, so it has no value in this round</translation>
        </message>
        <message>
            <source>「%1」不出「通过」，判定点不了它</source>
            <translation>"%1" has no "Passed" output, so the judge cannot use it</translation>
        </message>
        <message>
            <source>「%1」的规则 %2 两侧都空着，它的值每件都是空的，读它的这一项每件都判不合格</source>
            <translation>Rule %2 of "%1" has both sides empty: its value is empty for every part, so this item, which reads it, is judged NG on every part</translation>
        </message>
        <message>
            <source>计算%1</source>
            <translation>Calculation: %1</translation>
        </message>
        <message>
            <source>第 %1 条规则</source>
            <translation>Rule %1: </translation>
        </message>
        <message>
            <source>第 %1 条规则「%2」</source>
            <translation>Rule %1 "%2": </translation>
        </message>
        <message>
            <source>%1里的 {%2} 是多值字段（这一件可能不止一个值），用在只收一个值的地方：用 [k] 取第几个，或 min / max / sum / avg / count 汇总</source>
            <translation>%1{%2} is a multi-value field (this part may have more than one value) but is used where only one value is accepted: use [k] to take one, or combine them with min / max / sum / avg / count</translation>
        </message>
        <message>
            <source>PLC 分配表不是合法的 JSON：%1</source>
            <translation>The PLC assignment table is not valid JSON: %1</translation>
        </message>
        <message>
            <source>PLC 分配表要是一个数组（[ … ]）</source>
            <translation>The PLC assignment table must be an array ([ … ])</translation>
        </message>
        <message>
            <source>PLC 分配表第 %1 行不是 { … } 对象</source>
            <translation>Row %1 of the PLC assignment table is not a { … } object</translation>
        </message>
        <message>
            <source>PLC 分配表第 %1 行没有填 key</source>
            <translation>Row %1 of the PLC assignment table has no key</translation>
        </message>
        <message>
            <source>PLC 分配表第 %1 行的 key「%2」不是「节点.字段」的写法</source>
            <translation>The key "%2" in row %1 of the PLC assignment table is not in the form "node.field"</translation>
        </message>
        <message>
            <source>找全部</source>
            <translation>find all</translation>
        </message>
        <message>
            <source>最多找 %1 个</source>
            <translation>find at most %1</translation>
        </message>
        <message>
            <source>按分数排第 1 的那个（每次可能换一个）</source>
            <translation>the top-scoring one (it may be a different one each time)</translation>
        </message>
        <message>
            <source>最上面的那个</source>
            <translation>the topmost one</translation>
        </message>
        <message>
            <source>最左边的那个</source>
            <translation>the leftmost one</translation>
        </message>
        <message>
            <source>跟着「%1」（%2）的位置量</source>
            <translation>Measures at the position of "%1" (%2)</translation>
        </message>
        <message>
            <source>基准经「%1」来自「%2」（%3）</source>
            <translation>The base comes from "%2" (%3) via "%1"</translation>
        </message>
        <message>
            <source>「%1」开了逐个检测，但本节点没跟着逐个跑（见「%1」与本节点的体检）</source>
            <translation>"%1" has per-instance inspection turned on, but this node does not run per instance with it (see the health check of "%1" and of this node)</translation>
        </message>
        <message>
            <source>要每个都量，打开「%1」的「逐个检测」（专家参数）</source>
            <translation>to measure every one, turn on "Per-instance inspection" of "%1" (expert parameter)</translation>
        </message>
        <message>
            <source>%1：只量了%2，其余没量——只量这一个就够的话可忽略；%3</source>
            <translation>%1: only %2 is measured, the others are not — if measuring just that one is enough, ignore this; %3</translation>
        </message>
        <message>
            <source>模型改过，穴位是按旧模型示教的——到「穴位」页核对，或按新模型重新归位</source>
            <translation>The model has changed and the cavities were taught with the old model — check them on the "Cavities" page, or realign them with the new model</translation>
        </message>
        <message>
            <source>示教了 %1 个穴，查找个数只有 %2：多放的件查不出来，「穴位外」永远是 0——查找个数至少填 %3（穴位数 + 1）</source>
            <translation>%1 cavities are taught, but the find count is only %2: extra parts cannot be found and "Outside cavities" is always 0 — set the find count to at least %3 (cavities + 1)</translation>
        </message>
        <message>
            <source>查找个数 0 = 找全部：逐个检测的节拍与记录量随找到的个数线性增加（每个都跑一遍、检查项乘个数）——料盘个数固定时填上个数，或示教穴位</source>
            <translation>Find count 0 = find all: with per-instance inspection, cycle time and record volume grow linearly with the number found (each one is run once and check items multiply by the count) — if the tray holds a fixed number, enter that number, or teach cavities</translation>
        </message>
        <message>
            <source>「%1」</source>
            <translation>"%1"</translation>
        </message>
        <message>
            <source>等 %1 个</source>
            <translation> and others (%1 in total)</translation>
        </message>
        <message>
            <source>下游%1跟着本节点的位置量，只量排第 1 的那个——要每个都量，打开本节点的「逐个检测」（专家参数）</source>
            <translation>Downstream nodes measuring at this node's position (%1) only measure the first one — to measure every one, turn on "Per-instance inspection" of this node (expert parameter)</translation>
        </message>
        <message>
            <source>判定已停用：工位每件判不合格</source>
            <translation>Judge is disabled: the station judges every part NG</translation>
        </message>
        <message>
            <source>还没设条件：现在每件都放行</source>
            <translation>No condition set yet: every part is let through for now</translation>
        </message>
        <message>
            <source>比较值没填：运行时报配置错（「不等于（空）」会每件都放行）</source>
            <translation>The compare value is not filled in: a configuration error is reported at run time ("does not equal (empty)" would let every part through)</translation>
        </message>
        <message>
            <source>「%1.%2」是文字，判不了真假——用「等于」比较</source>
            <translation>"%1.%2" is text and cannot be judged true or false — use an "equals" comparison</translation>
        </message>
        <message>
            <source>「%1」归条件「%2」管，本节点不归它管（有不经过「%2」的来路）：「%2」不放行时读不到——删掉从分支连来的线，或在每支里各放一个</source>
            <translation>"%1" is governed by condition "%2", but this node is not (it has an input path that bypasses "%2"): when "%2" blocks, "%1" cannot be read — delete the wire coming from the branch, or put one in each branch</translation>
        </message>
        <message>
            <source>条件「%1」不放行的件本节点不跑，PLC / 上位机这一件收不到数据——把它连到条件之外</source>
            <translation>For parts that condition "%1" blocks, this node does not run and the PLC / host receives no data for that part — connect it outside the condition</translation>
        </message>
        <message>
            <source>条件「%1」不放行的件没有一个判定参与，判不合格——在条件之外留一个判定</source>
            <translation>Parts that condition "%1" blocks have no judge taking part and are judged NG — keep a judge outside the condition</translation>
        </message>
        <message>
            <source>「%1」%2：%3</source>
            <translation>"%1" %2: %3</translation>
        </message>
    </context>
    <context>
        <name>OcrParams</name>
        <message>
            <source>字符正则不合法：%1（位置 %2）</source>
            <translation>Invalid text regex: %1 (position %2)</translation>
        </message>
        <message>
            <source>字符最小宽 %1 大于最大宽 %2：筛选区间为空，HALCON select_shape 会直接报错</source>
            <translation>Min char width %1 is greater than max char width %2: the filter range is empty, and HALCON select_shape would report an error</translation>
        </message>
        <message>
            <source>字符最小高 %1 大于最大高 %2：筛选区间为空，HALCON select_shape 会直接报错</source>
            <translation>Min char height %1 is greater than max char height %2: the filter range is empty, and HALCON select_shape would report an error</translation>
        </message>
    </context>
    <context>
        <name>OcrTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>找文本超时，这一帧的字没找完，没法示教字模：缩小识别区域或调大「单帧找文本上限」后再示教</source>
            <translation>Text finding timed out and did not find all characters in this frame, so no templates can be taught: shrink the recognition region or increase "Text finding limit per frame", then teach again</translation>
        </message>
        <message>
            <source>识别区域在图外，这一帧没法示教字模：把件放好、区域落在图上再示教</source>
            <translation>The recognition region is outside the image, so templates cannot be taught from this frame: position the part so the region lies on the image, then teach again</translation>
        </message>
        <message>
            <source>找文本超时（find_text 超过 %1 ms）没找完：缩小识别区域、调大最小字符高，或调大「单帧找文本上限」</source>
            <translation>Text finding timed out (find_text exceeded %1 ms) before finishing: shrink the recognition region, raise the minimum character height, or increase "Text finding limit per frame"</translation>
        </message>
    </context>
    <context>
        <name>OcvTemplates</name>
        <message>
            <source>这一帧一个字也没分割出来，没法示教字模：先把分割调好（阈值、字宽高或自动分割）再示教</source>
            <translation>Not a single character was segmented in this frame, so no templates can be taught: tune the segmentation first (threshold, character size or automatic segmentation), then teach</translation>
        </message>
        <message>
            <source>字模写不了：%1（%2）</source>
            <translation>Cannot write templates: %1 (%2)</translation>
        </message>
        <message>
            <source>字模文件提交不了（改名失败，可能被别的程序占着）：%1</source>
            <translation>Cannot commit the template file (rename failed; another program may be holding it): %1</translation>
        </message>
        <message>
            <source>字模比对还没示教：把「示教字模计数」加一，下一帧就把当前分割出的字存成字模（要长期用请填「字模文件」）</source>
            <translation>Template verification has not been taught: increment "Teach templates counter" and the characters segmented in the next frame become the templates (fill in "Template file" to keep them)</translation>
        </message>
        <message>
            <source>字模文件不存在：%1（先示教：把「示教字模计数」加一）</source>
            <translation>Template file not found: %1 (teach first: increment "Teach templates counter")</translation>
        </message>
        <message>
            <source>字模文件里一张字模也没有：%1</source>
            <translation>The template file contains no templates: %1</translation>
        </message>
        <message>
            <source>字模文件读不了：%1（%2）</source>
            <translation>Cannot read the template file: %1 (%2)</translation>
        </message>
        <message>
            <source>字模是 %1 图示教的，这一帧是 %2：换了位深要重新示教字模</source>
            <translation>The templates were taught on a %1 image but this frame is %2: re-teach the templates after changing the bit depth</translation>
        </message>
    </context>
    <context>
        <name>ParamSet</name>
        <message>
            <source>键 %1 的值 %2 不在枚举表内</source>
            <translation>The value %2 of key %1 is not in the enum list</translation>
        </message>
    </context>
    <context>
        <name>PhotometricParams</name>
        <message>
            <source>%1 里的「%2」不是一个角度数值</source>
            <translation>"%2" in the %1 is not a valid angle value</translation>
        </message>
        <message>
            <source>光度立体至少要 3 张不同光向的图，现在只列了 %1 个图键</source>
            <translation>Photometric Stereo needs at least 3 images with different light directions, but only %1 image keys are listed</translation>
        </message>
        <message>
            <source>天顶角</source>
            <translation>zenith angles</translation>
        </message>
        <message>
            <source>方位角</source>
            <translation>azimuth angles</translation>
        </message>
        <message>
            <source>图键 %1 个、天顶角 %2 个、方位角 %3 个——三者必须一样多，而且顺序一一对应</source>
            <translation>%1 image keys, %2 zenith angles and %3 azimuth angles — all three counts must be equal, with the entries in matching order</translation>
        </message>
    </context>
    <context>
        <name>PhotometricTool</name>
        <message>
            <source>没有输入图：%1（光度立体要 %2 张，按「输入图键」里列的顺序）</source>
            <translation>No input image: %1 (Photometric Stereo needs %2 images, in the order listed in "Input image keys")</translation>
        </message>
        <message>
            <source>第 %1 张图「%2」是 %3×%4，与第一张的 %5×%6 不一致；光度立体要求 N 张同一视野、同一相机位置</source>
            <translation>Image %1 "%2" is %3×%4, which differs from the first image (%5×%6); Photometric Stereo requires all N images to share the same field of view and camera position</translation>
        </message>
        <message>
            <source>光向共面，解不出法线：四个光不能摆成一条线，方位角要绕着工件分开（例如 0/90/180/270）。HALCON 原话：%1</source>
            <translation>The light directions are coplanar, so the normals cannot be solved: the four lights must not lie in a line — spread their azimuth angles around the part (e.g. 0/90/180/270). HALCON message: %1</translation>
        </message>
        <message>
            <source>光度立体需要 HALCON **3D Metrology** 模块授权（不在 Foundation 里）。HALCON 原话：%1</source>
            <translation>Photometric Stereo requires a license for the HALCON **3D Metrology** module (not included in Foundation). HALCON message: %1</translation>
        </message>
        <message>
            <source>HALCON 授权出错（#%1：授权过期、找不到授权或连不上授权服务器）。HALCON 原话：%2</source>
            <translation>HALCON license error (#%1: license expired, no license found, or the license server is unreachable). HALCON says: %2</translation>
        </message>
        <message>
            <source>光度立体失败：%1</source>
            <translation>Photometric Stereo failed: %1</translation>
        </message>
        <message>
            <source>光度立体失败：未知异常</source>
            <translation>Photometric Stereo failed: unknown exception</translation>
        </message>
    </context>
    <context>
        <name>PixelToPhysicalParams</name>
        <message>
            <source>像素转物理：必须填上游节点名</source>
            <translation>Pixel to Physical: the upstream node name is required</translation>
        </message>
        <message>
            <source>像素转物理：换算长度/面积时必须填取值字段名</source>
            <translation>Pixel to Physical: the value field name is required when converting a length / area</translation>
        </message>
    </context>
    <context>
        <name>PixelToPhysicalTool</name>
        <message>
            <source>近似换算要一个位置：上游 %1 没有 row/col（也没有两端点、两条边），结果表里也没有图像源的图幅</source>
            <translation>Approximate conversion needs a position: upstream %1 has no row/col (nor two endpoints or two edges), and the result table has no Image Source image size either</translation>
        </message>
        <message>
            <source>本工位没有标定：请在工位定义的 calibration 字段指一份 .calib.json，或先在标定页做一次标定</source>
            <translation>This station has no calibration: point the calibration field of the station definition to a .calib.json file, or run a calibration on the Calibration page first</translation>
        </message>
        <message>
            <source>标定换算失败：像素点 (%1, %2) 映不到世界平面</source>
            <translation>Calibration conversion failed: pixel (%1, %2) cannot be mapped to the world plane</translation>
        </message>
        <message>
            <source>标定换算失败：这两个点映不到世界平面</source>
            <translation>Calibration conversion failed: these two points cannot be mapped to the world plane</translation>
        </message>
        <message>
            <source>标定换算失败：圆周上的点映不到世界平面</source>
            <translation>Calibration conversion failed: points on the circle cannot be mapped to the world plane</translation>
        </message>
        <message>
            <source>标定换算失败：锚点 (%1, %2) 处算不出局部比例</source>
            <translation>Calibration conversion failed: no local scale can be computed at anchor point (%1, %2)</translation>
        </message>
        <message>
            <source>未知的换算对象：%1</source>
            <translation>Unknown quantity to convert: %1</translation>
        </message>
    </context>
    <context>
        <name>PlcReadTool</name>
        <message>
            <source>本方案未配置通信（comm 段为空），无法使用 PLC 读节点</source>
            <translation>This recipe has no communication configured (the comm section is empty), so the PLC Read node cannot be used</translation>
        </message>
        <message>
            <source>未指定通道名</source>
            <translation>No channel name specified</translation>
        </message>
        <message>
            <source>通道 %1 返回 %2 个字，期望 %3</source>
            <translation>Channel %1 returned %2 words, expected %3</translation>
        </message>
    </context>
    <context>
        <name>PlcWriteParams</name>
        <message>
            <source>映射表不是合法 JSON（第 %1 个字符附近）：%2</source>
            <translation>The assignment table is not valid JSON (near character %1): %2</translation>
        </message>
        <message>
            <source>映射表必须是数组，形如 [{"key":"节点.字段",...}]</source>
            <translation>The assignment table must be an array, like [{"key":"node.field",...}]</translation>
        </message>
        <message>
            <source>映射表第 %1 行不是对象</source>
            <translation>Row %1 of the assignment table is not an object</translation>
        </message>
        <message>
            <source>映射表第 %1 行缺少 key</source>
            <translation>Row %1 of the assignment table has no key</translation>
        </message>
        <message>
            <source>映射表第 %1 行的 scale 为 %2，必须是非零有限值</source>
            <translation>Row %1 of the assignment table has scale %2; it must be a finite non-zero value</translation>
        </message>
    </context>
    <context>
        <name>PlcWriteTool</name>
        <message>
            <source>本方案未配置通信（comm 段为空），无法使用 PLC 写节点</source>
            <translation>This recipe has no communication configured (the comm section is empty), so the PLC Write node cannot be used</translation>
        </message>
        <message>
            <source>未指定通道名</source>
            <translation>No channel name specified</translation>
        </message>
        <message>
            <source>映射表第 %1 行：字段 %2 这一件有 %3 个值，PLC 一行只写一个——改填单值字段（只是排第 1 的）；逐个写出暂不支持</source>
            <translation>Assignment table row %1: field %2 has %3 values for this part, but a PLC row writes only one — use the single-value field instead (only the first one); writing them out one by one is not supported yet</translation>
        </message>
        <message>
            <source>映射表第 %1 行：字段 %2 的值不是数值</source>
            <translation>Assignment table row %1: the value of field %2 is not a number</translation>
        </message>
        <message>
            <source>映射表第 %1 行：字段 %2 为空</source>
            <translation>Assignment table row %1: field %2 is empty</translation>
        </message>
        <message>
            <source>映射表第 %1 行：结果表里没有字段 %2（上游节点是否失败？）</source>
            <translation>Assignment table row %1: field %2 is not in the result table (did the upstream node fail?)</translation>
        </message>
        <message>
            <source>映射表第 %1 行：字段 %2 的值 %3 乘 %4 后超出目标格式量程</source>
            <translation>Assignment table row %1: value %3 of field %2 times %4 is out of the range of the target format</translation>
        </message>
    </context>
    <context>
        <name>PluginCamera</name>
        <message>
            <source>vtable 为空</source>
            <translation>The vtable is null</translation>
        </message>
        <message>
            <source>插件实例创建失败</source>
            <translation>Failed to create the plugin instance</translation>
        </message>
        <message>
            <source>无法确定帧大小：payloadSize=%1，Width×Height=%2</source>
            <translation>Cannot determine the frame size: payloadSize=%1, Width×Height=%2</translation>
        </message>
        <message>
            <source>池块 %1 字节装不下新的 %2 字节：池只能 init 一次，换分辨率请重建相机对象</source>
            <translation>A %1-byte pool block cannot hold the new %2 bytes: init can run only once per pool; recreate the camera object to change the resolution</translation>
        </message>
        <message>
            <source>相机插件接口是 1.0，不提供参数描述</source>
            <translation>The camera plugin interface is 1.0, which provides no parameter descriptions</translation>
        </message>
        <message>
            <source>相机未打开</source>
            <translation>The camera is not open</translation>
        </message>
        <message>
            <source>相机没有参数 %1</source>
            <translation>The camera has no parameter %1</translation>
        </message>
        <message>
            <source>读参数 %1 的描述失败（返回码 %2）</source>
            <translation>Failed to read the description of parameter %1 (return code %2)</translation>
        </message>
    </context>
    <context>
        <name>PreprocessParams</name>
        <message>
            <source>%1 = %2 须为奇数：偶数掩码没有唯一的中心像素，滤波结果会相对原图整体偏半个像素</source>
            <translation>%1 = %2 must be odd: an even mask has no single center pixel, so the filtered result would shift by half a pixel relative to the original image</translation>
        </message>
    </context>
    <context>
        <name>PreprocessTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>帧平均只支持 byte 图，当前是 %1：请在上游转成 8 位灰度，或把帧平均关掉</source>
            <translation>Frame averaging only supports byte images, but this one is %1: convert it to 8-bit grayscale upstream, or turn frame averaging off</translation>
        </message>
    </context>
    <context>
        <name>RecipeCatalog</name>
        <message>
            <source>打不开 %1：%2</source>
            <translation>Cannot open %1: %2</translation>
        </message>
        <message>
            <source>%1 不是合法 JSON：%2（位置 %3）</source>
            <translation>%1 is not valid JSON: %2 (position %3)</translation>
        </message>
        <message>
            <source>%1 的顶层不是对象</source>
            <translation>The top level of %1 is not an object</translation>
        </message>
        <message>
            <source>方案目录不存在：%1</source>
            <translation>Recipe folder does not exist: %1</translation>
        </message>
        <message>
            <source>%1（读不开）</source>
            <translation>%1 (cannot be read)</translation>
        </message>
        <message>
            <source>%1（不是合法 JSON）</source>
            <translation>%1 (not valid JSON)</translation>
        </message>
        <message>
            <source>%1（写不了）</source>
            <translation>%1 (cannot be written)</translation>
        </message>
        <message>
            <source>%1（保存失败）</source>
            <translation>%1 (save failed)</translation>
        </message>
        <message>
            <source>这几份的编号没能固化：%1</source>
            <translation>Could not write the numbers into these recipes: %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
    </context>
    <context>
        <name>RecipeDoc</name>
        <message>
            <source>配方文件</source>
            <translation>the recipe file</translation>
        </message>
        <message>
            <source>配方没有写 flow（它引用的流程名）</source>
            <translation>The recipe does not set "flow" (the name of the flow it refers to)</translation>
        </message>
        <message>
            <source>打不开配方文件：%1（%2）</source>
            <translation>Cannot open recipe file: %1 (%2)</translation>
        </message>
        <message>
            <source>配方文件格式错：%1（偏移 %2）</source>
            <translation>Recipe file format error: %1 (offset %2)</translation>
        </message>
        <message>
            <source>配方文件的顶层不是对象：%1</source>
            <translation>The top level of the recipe file is not an object: %1</translation>
        </message>
        <message>
            <source>写不了配方文件：%1（%2）</source>
            <translation>Cannot write recipe file: %1 (%2)</translation>
        </message>
        <message>
            <source>配方保存失败：%1（%2）</source>
            <translation>Failed to save recipe: %1 (%2)</translation>
        </message>
        <message>
            <source>composeSolution: 输出指针为空</source>
            <translation>composeSolution: the output pointer is null</translation>
        </message>
        <message>
            <source>配方「%1」引用的流程是「%2」，但给进来的流程是「%3」</source>
            <translation>Recipe "%1" refers to flow "%2", but the flow passed in is "%3"</translation>
        </message>
        <message>
            <source>loadSolutionFile: 输出指针为空</source>
            <translation>loadSolutionFile: the output pointer is null</translation>
        </message>
        <message>
            <source>配方「%1」要的流程「%2」读不了：%3（找的是 %4）</source>
            <translation>Flow "%2" needed by recipe "%1" cannot be read: %3 (looked for %4)</translation>
        </message>
        <message>
            <source>这份方案说不出自己属于哪条流程，不能按配方存盘（%1）</source>
            <translation>It is not known which flow this recipe belongs to, so it cannot be saved in recipe form (%1)</translation>
        </message>
        <message>
            <source>建不了流程目录 %1：%2</source>
            <translation>Cannot create flow folder %1: %2</translation>
        </message>
        <message>
            <source>流程存不下来：%1</source>
            <translation>Cannot save the flow: %1</translation>
        </message>
    </context>
    <context>
        <name>RecipeManager</name>
        <message>
            <source>从「%1」切换到「%2」</source>
            <translation>Switch from "%1" to "%2"</translation>
        </message>
        <message>
            <source>（流程「%1」）</source>
            <translation> (flow "%1")</translation>
        </message>
        <message>
            <source>。

切换期间会停线，切完自动重新启动。</source>
            <translation>.

The line stops during the switch and restarts automatically when it is done.</translation>
        </message>
        <message>
            <source>

当前配方有未存的改动，会先保存到「%1」再切换。</source>
            <translation>

The current recipe has unsaved changes; they will be saved to "%1" before switching.</translation>
        </message>
    </context>
    <context>
        <name>RectifyParams</name>
        <message>
            <source>内外半径相等（都是 %1）：展开带没有厚度，得到的会是一张空图</source>
            <translation>Inner and outer radius are equal (both %1): the unwrap band has no thickness, and the result would be an empty image</translation>
        </message>
        <message>
            <source>起始角与终止角相等（都是 %1°）：展开不出任何角度范围；整圈请填 0 与 360</source>
            <translation>Start angle and end angle are equal (both %1°): there is no angle range to unwrap; for a full circle enter 0 and 360</translation>
        </message>
        <message>
            <source>裁剪区域太小（%1×%2 px）：至少要 1×1</source>
            <translation>Crop region too small (%1×%2 px): it must be at least 1×1</translation>
        </message>
        <message>
            <source>缩放输出的宽（%1）与高（%2）必须一起填或一起留 0</source>
            <translation>The output width (%1) and height (%2) for scaling must be set together or both left at 0</translation>
        </message>
    </context>
    <context>
        <name>RectifyTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>裁剪区域被基准推出图像（图 %1×%2）：本帧不出图</source>
            <translation>The base pushed the crop region off the image (image %1×%2): no image is output for this frame</translation>
        </message>
    </context>
    <context>
        <name>RegisterImage</name>
        <message>
            <source>读地址 %1 数量 %2 超出映像大小 %3</source>
            <translation>Read of %2 words at address %1 exceeds the register image size %3</translation>
        </message>
        <message>
            <source>写地址 %1 数量 %2 超出映像大小 %3</source>
            <translation>Write of %2 words at address %1 exceeds the register image size %3</translation>
        </message>
    </context>
    <context>
        <name>RemoteExecutor</name>
        <message>
            <source>参数 %1.%2 的值无法编成 JSON（类型 %3）</source>
            <translation>The value of parameter %1.%2 cannot be encoded as JSON (type %3)</translation>
        </message>
    </context>
    <context>
        <name>ScratchLinesParams</name>
        <message>
            <source>高阈值 %1 小于低阈值 %2：滞后阈值的高档不能比低档还低</source>
            <translation>High threshold %1 is less than low threshold %2: the upper hysteresis threshold cannot be lower than the lower one</translation>
        </message>
        <message>
            <source>最短长度 %1 大于最长长度 %2：这样筛不出任何线</source>
            <translation>Min length %1 is greater than max length %2: no line can pass the filter</translation>
        </message>
    </context>
    <context>
        <name>ScratchLinesTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>提线超时（lines_gauss 超过 %1 ms）没扫完：缩小检测区域、减小 sigma，或调大「单帧提线上限」</source>
            <translation>Line extraction timed out (lines_gauss exceeded %1 ms) before finishing: shrink the inspection region, reduce sigma, or increase "Line extraction limit per frame"</translation>
        </message>
    </context>
    <context>
        <name>SendResultParams</name>
        <message>
            <source>模板占位符 {%1}：结果表里没有这个字段（上游节点是否失败？）</source>
            <translation>Template placeholder {%1}: this field is not in the result table (did the upstream node fail?)</translation>
        </message>
        <message>
            <source>模板占位符 {%1}：这一件有 %2 个值，模板里只能放一个值的字段——改填单值字段（只是排第 1 的）；逐个发出暂不支持</source>
            <translation>Template placeholder {%1}: it has %2 values for this part, but a template can only hold single-value fields — use the single-value field instead (only the first one); sending them out one by one is not supported yet</translation>
        </message>
        <message>
            <source>模板占位符 {%1}：字段为空</source>
            <translation>Template placeholder {%1}: the field is empty</translation>
        </message>
    </context>
    <context>
        <name>SendResultTool</name>
        <message>
            <source>本方案未配置通信（comm 段为空），无法使用发送结果节点</source>
            <translation>This recipe has no communication configured (the comm section is empty), so the Send Result node cannot be used</translation>
        </message>
        <message>
            <source>未指定通道名</source>
            <translation>No channel name specified</translation>
        </message>
        <message>
            <source>报文模板为空，没有内容可发</source>
            <translation>The message template is empty; there is nothing to send</translation>
        </message>
    </context>
    <context>
        <name>SerialTransport</name>
        <message>
            <source>串口 %1 未打开</source>
            <translation>Serial port %1 is not open</translation>
        </message>
        <message>
            <source>串口 %1 写出失败：%2</source>
            <translation>Serial port %1 write failed: %2</translation>
        </message>
        <message>
            <source>串口 %1 写出超时（已写 %2/%3 字节）：%4</source>
            <translation>Serial port %1 write timed out (%2/%3 bytes written): %4</translation>
        </message>
        <message>
            <source>串口 %1 已断开（设备被拔出？）</source>
            <translation>Serial port %1 disconnected (device unplugged?)</translation>
        </message>
        <message>
            <source>串口 %1 读超时（%2 ms）</source>
            <translation>Serial port %1 read timed out (%2 ms)</translation>
        </message>
    </context>
    <context>
        <name>ShapeMatchParams</name>
        <message>
            <source>模板列表不是合法的 JSON 数组：%1</source>
            <translation>The template list is not a valid JSON array: %1</translation>
        </message>
        <message>
            <source>模板列表第 %1 项没有名字：名字是 HALCON 区分「这个实例是哪个模板匹到的」的唯一凭据</source>
            <translation>Item %1 of the template list has no name: the name is the only way HALCON can tell "which template matched this instance"</translation>
        </message>
        <message>
            <source>模板名「%1」重复了：HALCON 要求各模板的标识互不相同，否则查找时直接抛异常</source>
            <translation>Template name "%1" is duplicated: HALCON requires every template to have a distinct identifier, otherwise the search throws an exception</translation>
        </message>
        <message>
            <source>模板「%1」与前面某个模板的参考图主干名相同（%2）：两者的模型/轮廓/摘要三份资产会互相覆盖——请各自用一张单独的参考图</source>
            <translation>Template "%1" has the same reference image base name (%2) as an earlier template: their three assets (model / contours / summary) would overwrite each other — give each template its own reference image</translation>
        </message>
        <message>
            <source>模板列表是空数组：要么填至少一个模板，要么把这一项留空（留空 = 用上面那套单模板）</source>
            <translation>The template list is an empty array: either add at least one template, or leave this field empty (empty = use the single template above)</translation>
        </message>
        <message>
            <source>轮廓低阈（%1）不能高于高阈（%2）：滞后阈值要求高阈在上，否则接不上断头的轮廓</source>
            <translation>Contour low threshold (%1) cannot be higher than the high threshold (%2): hysteresis needs the high threshold on top, otherwise broken contours cannot be joined</translation>
        </message>
        <message>
            <source>isoScaleMin 必须 ≤ isoScaleMax</source>
            <translation>isoScaleMin must be ≤ isoScaleMax</translation>
        </message>
        <message>
            <source>scaleRowMin 必须 ≤ scaleRowMax</source>
            <translation>scaleRowMin must be ≤ scaleRowMax</translation>
        </message>
        <message>
            <source>scaleColMin 必须 ≤ scaleColMax</source>
            <translation>scaleColMin must be ≤ scaleColMax</translation>
        </message>
        <message>
            <source>contrastLow 必须 ≤ contrast（高阈）</source>
            <translation>contrastLow must be ≤ contrast (high threshold)</translation>
        </message>
        <message>
            <source>clutterContrast 必须 ≥ minContrast</source>
            <translation>clutterContrast must be ≥ minContrast</translation>
        </message>
        <message>
            <source>templateSmooth 必须是 0 或 ≥3 的奇数（3/5/7/9/11）</source>
            <translation>templateSmooth must be 0 or an odd number ≥ 3 (3/5/7/9/11)</translation>
        </message>
        <message>
            <source>minContrast（%1）必须 ≤ 对比度低阈（%2）：查找时要求的最小对比度不能比建模时提边的阈值还高（HALCON #8675）——把最小对比度调低，或把阈值设为 0 让 HALCON 自动估</source>
            <translation>minContrast (%1) must be ≤ the contrast low threshold (%2): the minimum contrast required when searching cannot be higher than the edge threshold used when building the model (HALCON #8675) — lower the minimum contrast, or set the thresholds to 0 to let HALCON estimate them</translation>
        </message>
    </context>
    <context>
        <name>ShapeMatchTool</name>
        <message>
            <source>%1文件不存在：%2</source>
            <translation>The %1 file does not exist: %2</translation>
        </message>
        <message>
            <source>%1为空：%2</source>
            <translation>The %1 is empty: %2</translation>
        </message>
        <message>
            <source>%1超出参考图：%2</source>
            <translation>The %1 extends beyond the reference image: %2</translation>
        </message>
        <message>
            <source>写训练摘要失败：%1</source>
            <translation>Failed to write training summary: %1</translation>
        </message>
        <message>
            <source>写训练摘要失败（磁盘空间或权限）：%1</source>
            <translation>Failed to write training summary (disk space or permissions): %1</translation>
        </message>
        <message>
            <source>训练摘要不存在：%1</source>
            <translation>Training summary does not exist: %1</translation>
        </message>
        <message>
            <source>训练摘要缺重心：%1</source>
            <translation>Training summary has no centroid: %1</translation>
        </message>
        <message>
            <source>refImage 为空，无法训练</source>
            <translation>refImage is empty; cannot train</translation>
        </message>
        <message>
            <source>模型区域（行 %1–%2，列 %3–%4）完全落在参考图（%5×%6）之外：参考图多半不是当前工作图——先点「训练」用当前帧作参考图，再画区域。参考图：%7</source>
            <translation>The model region (rows %1–%2, columns %3–%4) lies entirely outside the reference image (%5×%6): the reference image is probably not the current working image — first click "Train" to use the current frame as the reference image, then draw the region. Reference image: %7</translation>
        </message>
        <message>
            <source>掩模</source>
            <translation>mask</translation>
        </message>
        <message>
            <source>训练区为空（被掩模全部遮住或区域尺寸为 0）</source>
            <translation>The training region is empty (fully covered by the mask, or the region size is 0)</translation>
        </message>
        <message>
            <source>负区域</source>
            <translation>clutter region</translation>
        </message>
        <message>
            <source>负区域与模型轮廓相交，请把负区域画在轮廓之外</source>
            <translation>The clutter region intersects the model contour; draw the clutter region outside the contour</translation>
        </message>
        <message>
            <source>提交模型资产失败（无法替换旧文件）：%1；已删除 %2，请重新训练</source>
            <translation>Failed to commit model assets (old files could not be replaced): %1; %2 has been deleted — please retrain</translation>
        </message>
        <message>
            <source>提交模型资产失败（无法替换旧文件）：%1；无法删除 %2，请手动删除后重新训练</source>
            <translation>Failed to commit model assets (old files could not be replaced): %1; %2 could not be deleted — delete it manually, then retrain</translation>
        </message>
        <message>
            <source>负区域与模型轮廓相交或过近（HALCON #8515），请把负区域画在轮廓之外</source>
            <translation>The clutter region intersects or is too close to the model contour (HALCON #8515); draw the clutter region outside the contour</translation>
        </message>
        <message>
            <source>训练区里提不出足够的边缘点（HALCON #8510）：模型区域可能落在空白、全黑或全饱和处，或对比度阈值设得太高——把模型区域画到有清晰轮廓的地方，或把对比度/低阈设为 0（自动）再训。参考图：%1</source>
            <translation>Not enough edge points can be extracted in the training region (HALCON #8510): the model region may lie on a blank, all-black or fully saturated area, or the contrast threshold is set too high — draw the model region where there are clear contours, or set contrast / low threshold to 0 (auto) and train again. Reference image: %1</translation>
        </message>
        <message>
            <source>参考图上的模型区域为空（HALCON #3111）：区域可能画在参考图之外，参考图多半不是当前工作图——先点「训练」用当前帧作参考图。参考图：%1</source>
            <translation>The model region on the reference image is empty (HALCON #3111): the region may be drawn outside the reference image, which is probably not the current working image — first click "Train" to use the current frame as the reference image. Reference image: %1</translation>
        </message>
        <message>
            <source>最小对比度高于对比度阈值（HALCON #8675）：把 minContrast 调低，或把对比度阈值设为 0（自动）。参考图：%1</source>
            <translation>The min contrast is higher than the contrast threshold (HALCON #8675): lower minContrast, or set the contrast threshold to 0 (auto). Reference image: %1</translation>
        </message>
        <message>
            <source>训练失败（%1）：%2</source>
            <translation>Training failed (%1): %2</translation>
        </message>
        <message>
            <source>模板「%1」训练失败：%2</source>
            <translation>Training of template "%1" failed: %2</translation>
        </message>
        <message>
            <source>模板列表里一个启用的模板都没有：至少勾选一个</source>
            <translation>No template in the template list is enabled: check at least one</translation>
        </message>
        <message>
            <source>模板「%1」训练时用的平滑尺寸是 %2，而模板「%3」是 %4——查找时整幅图只能按一个尺寸平滑，两者必有一个匹不准。请把「纹理模板」关掉、或把「模板平滑」手工填成同一个数</source>
            <translation>Template "%1" was trained with smoothing size %2, but template "%3" with %4 — the search can smooth the whole image with only one size, so one of them will not match accurately. Turn "Texture template" off, or set "Template smoothing" manually to the same number</translation>
        </message>
        <message>
            <source>磁盘上的模型是按另一组建模参数训练的（摘要不匹配），请填 refImage 或递增 trainRequest 重训</source>
            <translation>The model on disk was trained with different model parameters (summary mismatch); set refImage or increment trainRequest to retrain</translation>
        </message>
        <message>
            <source>参考图与训练时不同（%1 ≠ %2），请重训</source>
            <translation>The reference image differs from the one used in training (%1 ≠ %2); please retrain</translation>
        </message>
        <message>
            <source>模型文件未保存负区域，请重新训练</source>
            <translation>The model file does not include the clutter region; please retrain</translation>
        </message>
        <message>
            <source>读模型失败（%1）：%2</source>
            <translation>Failed to read model (%1): %2</translation>
        </message>
        <message>
            <source>未训练：模型区域/建模参数已改，而磁盘上的模型是按旧输入训的（不能复用），又没有参考图可重训 —— 请填 refImage 或递增 trainRequest 重训</source>
            <translation>Not trained: the model region / model parameters were changed, the model on disk was trained on the old inputs (cannot be reused), and there is no reference image to retrain from — set refImage or increment trainRequest to retrain</translation>
        </message>
        <message>
            <source>未训练：模型文件 %1 是旧版经典模型（.shm），本版本不再读取，请填 refImage 并点「训练」重建</source>
            <translation>Not trained: model file %1 is an old classic model (.shm), which this version no longer reads; set refImage and click "Train" to rebuild it</translation>
        </message>
        <message>
            <source>未训练：%1</source>
            <translation>Not trained: %1</translation>
        </message>
        <message>
            <source>未训练：没有模型文件也没有参考图</source>
            <translation>Not trained: no model file and no reference image</translation>
        </message>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>超时（%1 ms）——按代价排：缩放模式=各向异性最贵，其次相似度过低（现 %2），再次搜索区过大</source>
            <translation>Timeout (%1 ms) — causes ranked by cost: scale mode = anisotropic is the most expensive, then min score too low (now %2), then search region too large</translation>
        </message>
        <message>
            <source>穴位容差 %1 大于相邻穴间距的一半，按 %2 算</source>
            <translation>Cavity tolerance %1 is more than half the spacing between neighboring cavities; %2 is used instead</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>SimCamera</name>
        <message>
            <source>回放目录不存在：%1</source>
            <translation>Replay folder does not exist: %1</translation>
        </message>
        <message>
            <source>回放目录里没有图片：%1</source>
            <translation>The replay folder has no images: %1</translation>
        </message>
        <message>
            <source>读第一张图失败 %1：%2</source>
            <translation>Failed to read the first image %1: %2</translation>
        </message>
        <message>
            <source>池块 %1 字节装不下新图幅 %2×%3（需 %4 字节）：池只能 init 一次，换图幅请新建相机对象</source>
            <translation>A %1-byte pool block cannot hold the new %2×%3 image (%4 bytes needed): init can run only once per pool; create a new camera object to change the image size</translation>
        </message>
    </context>
    <context>
        <name>SlaveAgent</name>
        <message>
            <source>本机没有工位 %1</source>
            <translation>This slave has no station %1</translation>
        </message>
        <message>
            <source>不认识的控制动作 %1</source>
            <translation>Unknown control action %1</translation>
        </message>
        <message>
            <source>本机没有接控制回调，无法执行 %1</source>
            <translation>No control callback is registered on this slave; cannot perform %1</translation>
        </message>
        <message>
            <source>本机没有接取图回调</source>
            <translation>No image-fetch callback is registered on this slave</translation>
        </message>
        <message>
            <source>取到的图像为空</source>
            <translation>The fetched image is empty</translation>
        </message>
        <message>
            <source>第 %1/%2 片发送失败：%3</source>
            <translation>Failed to send chunk %1/%2: %3</translation>
        </message>
        <message>
            <source>本机没有接件号发号器</source>
            <translation>No part-number issuer is registered on this slave</translation>
        </message>
    </context>
    <context>
        <name>SlaveChannel</name>
        <message>
            <source>从站通道 %1 工作线程启动失败</source>
            <translation>Slave channel %1 worker thread failed to start</translation>
        </message>
        <message>
            <source>从站通道 %1 监听未在 3 秒内就绪</source>
            <translation>Slave channel %1 did not start listening within 3 s</translation>
        </message>
        <message>
            <source>从站通道 %1 监听端口 %2 失败：%3</source>
            <translation>Slave channel %1 failed to listen on port %2: %3</translation>
        </message>
        <message>
            <source>从站通道 %1 不发字节：从站只应答主站的请求</source>
            <translation>Slave channel %1 does not send bytes: a slave only answers requests from the master</translation>
        </message>
    </context>
    <context>
        <name>Solution</name>
        <message>
            <source>方案 / 流程文件</source>
            <translation>the recipe / flow file</translation>
        </message>
        <message>
            <source>工位名重复：%1</source>
            <translation>Duplicate station name: %1</translation>
        </message>
        <message>
            <source>打不开方案文件：%1（%2）</source>
            <translation>Cannot open recipe file: %1 (%2)</translation>
        </message>
        <message>
            <source>方案 JSON 无效：%1 @%2</source>
            <translation>Invalid recipe JSON: %1 @%2</translation>
        </message>
        <message>
            <source>写不了方案文件：%1（%2）</source>
            <translation>Cannot write recipe file: %1 (%2)</translation>
        </message>
        <message>
            <source>方案文件写入不完整：%1</source>
            <translation>The recipe file was only partly written: %1</translation>
        </message>
        <message>
            <source>方案文件落盘失败：%1（%2）</source>
            <translation>Failed to write the recipe file to disk: %1 (%2)</translation>
        </message>
        <message>
            <source>工位不存在：%1</source>
            <translation>Station not found: %1</translation>
        </message>
        <message>
            <source>工位 %1 没有节点 %2</source>
            <translation>Station %1 has no node %2</translation>
        </message>
        <message>
            <source>类型 %1 没有任何参数</source>
            <translation>Type %1 has no parameters</translation>
        </message>
        <message>
            <source>类型 %1 未登记：算子插件没加载（看插件面板的跳过原因）</source>
            <translation>Type %1 is not registered: its tool plugin is not loaded (see the skip reason in the plugin panel)</translation>
        </message>
        <message>
            <source>节点 %1 没有参数 %2</source>
            <translation>Node %1 has no parameter %2</translation>
        </message>
        <message>
            <source>节点 %1 的参数 %2 锁定：它是流程结构的一部分，不能改</source>
            <translation>Parameter %2 of node %1 is locked: it is part of the flow structure and cannot be changed</translation>
        </message>
        <message>
            <source>节点不存在：%1</source>
            <translation>Node not found: %1</translation>
        </message>
        <message>
            <source>方案里没有相机 %1</source>
            <translation>There is no camera %1 in the recipe</translation>
        </message>
        <message>
            <source>参数名为空</source>
            <translation>The parameter name is empty</translation>
        </message>
        <message>
            <source>触发线为空</source>
            <translation>The trigger line is empty</translation>
        </message>
        <message>
            <source>触发边沿只认 RisingEdge / FallingEdge（当前 %1）</source>
            <translation>The trigger edge must be RisingEdge / FallingEdge (currently %1)</translation>
        </message>
        <message>
            <source>触发延时不得为负（当前 %1 µs）</source>
            <translation>The trigger delay cannot be negative (currently %1 µs)</translation>
        </message>
        <message>
            <source>触发超时至少 1 ms（当前 %1）</source>
            <translation>The trigger timeout must be at least 1 ms (currently %1)</translation>
        </message>
        <message>
            <source>相机名为空</source>
            <translation>The camera name is empty</translation>
        </message>
        <message>
            <source>相机 %1 重复</source>
            <translation>Camera %1 is listed more than once</translation>
        </message>
        <message>
            <source>图像来源只能是 camera / file / folder：%1</source>
            <translation>The image source can only be camera / file / folder: %1</translation>
        </message>
        <message>
            <source>塔灯指的 IO 设备 %1 不在方案的 IO 设备里</source>
            <translation>The IO device %1 for the tower light is not among the recipe's IO devices</translation>
        </message>
        <message>
            <source>工位 %1：IO 触发指的 IO 设备 %2 不在方案的 IO 设备里</source>
            <translation>Station %1: the IO device %2 for the IO trigger is not among the recipe's IO devices</translation>
        </message>
        <message>
            <source>工位 %1：结果信号指的 IO 设备 %2 不在方案的 IO 设备里</source>
            <translation>Station %1: the IO device %2 for result signals is not among the recipe's IO devices</translation>
        </message>
        <message>
            <source>工位 %1：通信触发还没接上（M4-T4），先用软触发或硬触发</source>
            <translation>Station %1: communication trigger is not hooked up yet (M4-T4); use software or hardware trigger for now</translation>
        </message>
        <message>
            <source>工位 %1：图像来源是文件 / 文件夹，没有相机，不支持硬触发</source>
            <translation>Station %1: the image source is a file / folder with no camera, so hardware trigger is not supported</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集只能用在软触发 / IO 触发工位（一次触发拍一组）</source>
            <translation>Station %1: multi-frame capture only works on software-trigger / IO-trigger stations (one trigger takes a group)</translation>
        </message>
        <message>
            <source>工位 %1：图像来源是文件 / 文件夹，不能多帧采集</source>
            <translation>Station %1: the image source is a file / folder, so multi-frame capture is not possible</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集的相机 %2 还被工位 %3 用着（逐帧改参会搅乱它）</source>
            <translation>Station %1: camera %2 for multi-frame capture is also used by station %3 (per-frame parameter changes would disturb that station)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集的光源设备 %2 不在方案的 IO 设备里</source>
            <translation>Station %1: the light device %2 for multi-frame capture is not among the recipe's IO devices</translation>
        </message>
        <message>
            <source>相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5）</source>
            <translation>Camera %1 is shared by stations with different trigger modes (station %2 is %3, station %4 is %5)</translation>
        </message>
        <message>
            <source>相机 %1 被触发边沿 / 延时不同的工位共用（工位 %2 与工位 %3）：相机只有一份触发设置</source>
            <translation>Camera %1 is shared by stations with different trigger edges / delays (station %2 and station %3): a camera has only one set of trigger settings</translation>
        </message>
        <message>
            <source>相机 %1 缺品牌</source>
            <translation>Camera %1 has no brand</translation>
        </message>
        <message>
            <source>相机名 %1 已被占用</source>
            <translation>The camera name %1 is already in use</translation>
        </message>
        <message>
            <source>IO 输入线不得为负（当前 %1）</source>
            <translation>The IO input line cannot be negative (currently %1)</translation>
        </message>
        <message>
            <source>IO 触发沿只认 RisingEdge / FallingEdge（当前 %1）</source>
            <translation>The IO trigger edge must be RisingEdge / FallingEdge (currently %1)</translation>
        </message>
        <message>
            <source>结果输出线只认 -1（不接）或非负（当前 OK %1 / NG %2）</source>
            <translation>Result output lines must be -1 (not connected) or non-negative (currently OK %1 / NG %2)</translation>
        </message>
        <message>
            <source>结果脉冲宽度要大于 0 ms（当前 %1）</source>
            <translation>The result pulse width must be greater than 0 ms (currently %1)</translation>
        </message>
    </context>
    <context>
        <name>Station</name>
        <message>
            <source>工位缺 name</source>
            <translation>A station has no name</translation>
        </message>
        <message>
            <source>工位 %1：未知触发模式 %2</source>
            <translation>Station %1: unknown trigger mode %2</translation>
        </message>
        <message>
            <source>工位 %1：触发边沿只认 RisingEdge / FallingEdge（当前 %2）</source>
            <translation>Station %1: the trigger edge must be RisingEdge / FallingEdge (currently %2)</translation>
        </message>
        <message>
            <source>工位 %1：触发延时不得为负（当前 %2 µs）</source>
            <translation>Station %1: the trigger delay cannot be negative (currently %2 µs)</translation>
        </message>
        <message>
            <source>工位 %1：IO 触发要指明 IO 设备（trigger.ioDevice）</source>
            <translation>Station %1: IO trigger needs an IO device (trigger.ioDevice)</translation>
        </message>
        <message>
            <source>工位 %1：IO 输入线号不得为负（当前 %2）</source>
            <translation>Station %1: the IO input line number cannot be negative (currently %2)</translation>
        </message>
        <message>
            <source>工位 %1：IO 触发沿只认 RisingEdge / FallingEdge（当前 %2）</source>
            <translation>Station %1: the IO trigger edge must be RisingEdge / FallingEdge (currently %2)</translation>
        </message>
        <message>
            <source>工位 %1：结果信号要指明 IO 设备（outputs.device）</source>
            <translation>Station %1: result signals need an IO device (outputs.device)</translation>
        </message>
        <message>
            <source>工位 %1：结果信号线号只认 -1（不接）或 ≥ 0</source>
            <translation>Station %1: result signal line numbers must be -1 (not connected) or ≥ 0</translation>
        </message>
        <message>
            <source>工位 %1：结果信号至少要接 OK 或 NG 一路</source>
            <translation>Station %1: result signals need at least an OK or an NG line</translation>
        </message>
        <message>
            <source>工位 %1：结果脉冲宽度要大于 0 ms（当前 %2）</source>
            <translation>Station %1: the result pulse width must be greater than 0 ms (currently %2)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集至少要一步（capture.steps）</source>
            <translation>Station %1: multi-frame capture needs at least one step (capture.steps)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集第 %2 步的相机参数 %3 不能逐帧切换（结构 / 触发参数）</source>
            <translation>Station %1: camera parameter %3 in step %2 of multi-frame capture cannot change per frame (structural / trigger parameter)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集第 %2 步的光源键 %3 要写成「设备:通道」</source>
            <translation>Station %1: light key %3 in step %2 of multi-frame capture must be written as "device:channel"</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集第 %2 步的光源 %3 亮度 %4 超出 0–1000</source>
            <translation>Station %1: brightness %4 of light %3 in step %2 of multi-frame capture is outside 0–1000</translation>
        </message>
        <message>
            <source>工位 %1：heartbeatMs 不得小于 100（当前 %2），喂狗间隔等于一轮流程耗时，周期比节拍短会持续误报</source>
            <translation>Station %1: heartbeatMs cannot be less than 100 (currently %2); the watchdog is fed once per flow round, so a period shorter than the cycle time keeps raising false alarms</translation>
        </message>
        <message>
            <source>工位 %1：budgetMs 不得为负（当前 %2）</source>
            <translation>Station %1: budgetMs cannot be negative (currently %2)</translation>
        </message>
        <message>
            <source>工位 %1：v1 队列策略只支持 DropOldest</source>
            <translation>Station %1: in v1 the queue policy only supports DropOldest</translation>
        </message>
        <message>
            <source>工位 %1：队列容量或帧龄非法</source>
            <translation>Station %1: invalid queue capacity or frame age</translation>
        </message>
        <message>
            <source>工位 %1 流程：%2</source>
            <translation>Station %1 flow: %2</translation>
        </message>
    </context>
    <context>
        <name>StationRunner</name>
        <message>
            <source>工位已被强制终止，需重启进程</source>
            <translation>The station was force-terminated; restart the process</translation>
        </message>
        <message>
            <source>工位 %1 已停止，请求作废</source>
            <translation>Station %1 stopped; request discarded</translation>
        </message>
        <message>
            <source>节点不存在：%1</source>
            <translation>Node not found: %1</translation>
        </message>
        <message>
            <source>节点 %1 没有参数 %2</source>
            <translation>Node %1 has no parameter %2</translation>
        </message>
        <message>
            <source>工位 %1 这一轮被中止</source>
            <translation>Station %1: this run was aborted</translation>
        </message>
        <message>
            <source>工位 %1 等帧超时（等了 %2 ms 没有新帧）</source>
            <translation>Station %1 timed out waiting for a frame (no new frame after %2 ms)</translation>
        </message>
        <message>
            <source>工位 %1 没在运行</source>
            <translation>Station %1 is not running</translation>
        </message>
        <message>
            <source>工位 %1 是 %2 触发，按请求运行只支持软触发 / IO 触发工位</source>
            <translation>Station %1 uses %2 trigger; run-on-request only supports software / IO triggered stations</translation>
        </message>
        <message>
            <source>工位 %1 配了多帧采集，不支持按请求运行</source>
            <translation>Station %1 has multi-frame capture configured; run-on-request is not supported</translation>
        </message>
        <message>
            <source>请求号不能为 0</source>
            <translation>Request ID must not be 0</translation>
        </message>
        <message>
            <source>回复回调为空</source>
            <translation>Reply callback is empty</translation>
        </message>
        <message>
            <source>节点 %1 的临时参数不合规格：%2</source>
            <translation>Transient parameters of node %1 do not match the spec: %2</translation>
        </message>
        <message>
            <source>工位 %1 正在等上一次触发的帧，不能再上膛</source>
            <translation>Station %1 is still waiting for the frame of the previous trigger; cannot arm again</translation>
        </message>
        <message>
            <source>工位 %1 触发失败（相机拒绝软触发或没在取流）</source>
            <translation>Station %1 trigger failed (camera rejected the software trigger or is not grabbing)</translation>
        </message>
        <message>
            <source>工位 %1 的请求已取消</source>
            <translation>Station %1: request cancelled</translation>
        </message>
        <message>
            <source>节点 %1 的临时参数应用失败：%2</source>
            <translation>Failed to apply transient parameters of node %1: %2</translation>
        </message>
    </context>
    <context>
        <name>StorageConfig</name>
        <message>
            <source>数据根目录为空</source>
            <translation>No data root folder is set</translation>
        </message>
        <message>
            <source>数据根目录不能是盘根（%1），请建一个子目录，例如 %2QuartzData</source>
            <translation>The data root folder cannot be a drive root (%1); create a subfolder, e.g. %2QuartzData</translation>
        </message>
        <message>
            <source>数据根目录不能是网络路径（%1）：库用的 WAL 不支持网络盘，请配本机磁盘上的目录</source>
            <translation>The data root folder cannot be a network path (%1): the database uses WAL, which does not support network drives; use a folder on a local disk</translation>
        </message>
        <message>
            <source>数据根目录在映射的网络盘上（%1）：库用的 WAL 不支持网络盘，请配本机磁盘上的目录</source>
            <translation>The data root folder is on a mapped network drive (%1): the database uses WAL, which does not support network drives; use a folder on a local disk</translation>
        </message>
        <message>
            <source>建不出目录 %1</source>
            <translation>Cannot create folder %1</translation>
        </message>
        <message>
            <source>写不了 %1：%2</source>
            <translation>Cannot write %1: %2</translation>
        </message>
        <message>
            <source>写 %1 失败：%2</source>
            <translation>Failed to write %1: %2</translation>
        </message>
        <message>
            <source>不按天删</source>
            <translation>No deletion by age</translation>
        </message>
        <message>
            <source>%1 天</source>
            <translation>%1 days</translation>
        </message>
        <message>
            <source>OK 图保留：%1 → %2</source>
            <translation>Keep OK images: %1 → %2</translation>
        </message>
        <message>
            <source>NG 图保留：%1 → %2</source>
            <translation>Keep NG images: %1 → %2</translation>
        </message>
        <message>
            <source>NG 至少留：%1 → %2 天</source>
            <translation>Keep NG at least: %1 → %2 days</translation>
        </message>
        <message>
            <source>图占用上限：%1 → %2 GB</source>
            <translation>Image space limit: %1 → %2 GB</translation>
        </message>
        <message>
            <source>不限</source>
            <translation>Unlimited</translation>
        </message>
        <message>
            <source>数据盘至少留：%1 → %2 GB</source>
            <translation>Keep free on the data disk at least: %1 → %2 GB</translation>
        </message>
        <message>
            <source>到上限时：停止存图 → 滚动删最旧的</source>
            <translation>At the limit: stop saving images → delete the oldest on a rolling basis</translation>
        </message>
        <message>
            <source>记录保留：%1 → %2</source>
            <translation>Keep records: %1 → %2</translation>
        </message>
    </context>
    <context>
        <name>SurfaceTextureParams</name>
        <message>
            <source>高斯差分带通要求「带通 σ 大」(%1) 大于「低通 σ」(%2)，否则通带是空的，输出全零</source>
            <translation>The DoG band-pass requires "Band-pass large σ" (%1) to be greater than "Low-pass σ" (%2); otherwise the pass band is empty and the output is all zeros</translation>
        </message>
    </context>
    <context>
        <name>SurfaceTextureTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
    </context>
    <context>
        <name>TcpClientTransport</name>
        <message>
            <source>链路未连接（%1:%2）</source>
            <translation>Link not connected (%1:%2)</translation>
        </message>
        <message>
            <source>写出失败：%1</source>
            <translation>Write failed: %1</translation>
        </message>
        <message>
            <source>写出超时（已写 %1/%2 字节）：%3</source>
            <translation>Write timed out (%1/%2 bytes written): %3</translation>
        </message>
        <message>
            <source>对端已断开（%1:%2）</source>
            <translation>Peer disconnected (%1:%2)</translation>
        </message>
        <message>
            <source>读超时（%1 ms）</source>
            <translation>Read timed out (%1 ms)</translation>
        </message>
    </context>
    <context>
        <name>TcpServerTransport</name>
        <message>
            <source>无客户端连接（监听端口 %1）</source>
            <translation>No client connected (listening on port %1)</translation>
        </message>
        <message>
            <source>写出失败：%1</source>
            <translation>Write failed: %1</translation>
        </message>
        <message>
            <source>写出超时（已写 %1/%2 字节）：%3</source>
            <translation>Write timed out (%1/%2 bytes written): %3</translation>
        </message>
        <message>
            <source>未在监听</source>
            <translation>Not listening</translation>
        </message>
        <message>
            <source>客户端已断开</source>
            <translation>Client disconnected</translation>
        </message>
        <message>
            <source>读超时（%1 ms）</source>
            <translation>Read timed out (%1 ms)</translation>
        </message>
    </context>
    <context>
        <name>TemplateTool</name>
        <message>
            <source>模拟失败（simulateFail=true）</source>
            <translation>Simulated failure (simulateFail=true)</translation>
        </message>
    </context>
    <context>
        <name>ToolHelpers</name>
        <message>
            <source>上游缺字段：%1</source>
            <translation>Upstream field missing: %1</translation>
        </message>
        <message>
            <source>上游字段为空：%1</source>
            <translation>Upstream field is empty: %1</translation>
        </message>
        <message>
            <source>上游字段「%1」这一件有 %2 个值，这里只接一个值——改读单值字段（只是排第 1 的）</source>
            <translation>Upstream field "%1" has %2 values for this part, but only one value is accepted here — read the single-value field instead (only the first one)</translation>
        </message>
        <message>
            <source>上游字段不是数值：%1</source>
            <translation>Upstream field is not a number: %1</translation>
        </message>
    </context>
    <context>
        <name>TowerLight</name>
        <message>
            <source>塔灯要指明 IO 设备（io.tower.device）</source>
            <translation>The tower light must specify an IO device (io.tower.device)</translation>
        </message>
        <message>
            <source>塔灯线号只认 -1（不接）或 ≥ 0（当前 %1）</source>
            <translation>Tower light output numbers must be -1 (not wired) or ≥ 0 (current: %1)</translation>
        </message>
        <message>
            <source>塔灯一路都没接（green / yellow / red / buzzer 全是 -1）</source>
            <translation>No tower light output is wired (green / yellow / red / buzzer are all -1)</translation>
        </message>
    </context>
    <context>
        <name>TrendEdgeParams</name>
        <message>
            <source>sigma=%1 过大：须 ≤ 0.5×搜索半长（当前半长 %2）</source>
            <translation>sigma=%1 is too large: it must be ≤ 0.5 × "Search half-length" (currently %2)</translation>
        </message>
        <message>
            <source>路径两端点重合（(%1, %2)）：方向没有定义</source>
            <translation>The path's two end points coincide ((%1, %2)): the direction is undefined</translation>
        </message>
        <message>
            <source>圆弧起止角相等（都是 %1°）：所有点会重合在一处；整圈请填 0 与 360</source>
            <translation>The arc's start and end angles are equal (both %1°): all points would coincide; for a full circle enter 0 and 360</translation>
        </message>
    </context>
    <context>
        <name>TrendEdgeTool</name>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>路径经基准变换后退化成一点：基准矩阵可能是奇异的</source>
            <translation>The path collapsed to a point after the base transform: the base matrix may be singular</translation>
        </message>
        <message>
            <source>%1 个点一处也没找到边（threshold=%2）：检查阈值、搜索半长与路径位置</source>
            <translation>Not a single edge was found at %1 points (threshold=%2): check the threshold, the search half-length and the path position</translation>
        </message>
        <message>
            <source>边的走势不合格：缺陷 %1 段，最大偏离 %2，最大突变 %3，量到 %4/%5</source>
            <translation>Edge trend failed: %1 defects, max deviation %2, max jump %3, found %4/%5</translation>
        </message>
    </context>
    <context>
        <name>UdpTransport</name>
        <message>
            <source>UDP 链路未打开（%1:%2）</source>
            <translation>UDP link not open (%1:%2)</translation>
        </message>
        <message>
            <source>UDP 发送失败（%1:%2）：%3</source>
            <translation>UDP send failed (%1:%2): %3</translation>
        </message>
        <message>
            <source>UDP 数据报未发全（已发 %1/%2 字节）</source>
            <translation>UDP datagram not fully sent (%1/%2 bytes sent)</translation>
        </message>
        <message>
            <source>UDP 读超时（%1 ms）</source>
            <translation>UDP read timed out (%1 ms)</translation>
        </message>
    </context>
    <context>
        <name>VariationCompareParams</name>
        <message>
            <source>差异面积下限 %1 大于上限 %2：这样筛不出任何东西</source>
            <translation>Min difference area %1 is greater than the max %2: nothing can pass the filter</translation>
        </message>
        <message>
            <source>要从文件夹训练，但「训练文件夹」是空的</source>
            <translation>Training from a folder was requested, but "Training folder" is empty</translation>
        </message>
    </context>
    <context>
        <name>VariationCompareTool</name>
        <message>
            <source>写模型失败：%1</source>
            <translation>Failed to write model: %1</translation>
        </message>
        <message>
            <source>写元数据失败：%1</source>
            <translation>Failed to write metadata: %1</translation>
        </message>
        <message>
            <source>提交模型文件失败：%1</source>
            <translation>Failed to commit model file: %1</translation>
        </message>
        <message>
            <source>模型文件不存在：%1（请先示教）</source>
            <translation>Model file does not exist: %1 (teach first)</translation>
        </message>
        <message>
            <source>元数据不存在：%1（模型与它是一对，缺一不可）</source>
            <translation>Metadata does not exist: %1 (it forms a pair with the model; both are required)</translation>
        </message>
        <message>
            <source>模型是在「按基准摆正 = %1」下训练的，当前设置是 %2：训练与比对必须在同一个坐标系里，请改回来或重新示教</source>
            <translation>The model was trained with "Align by base = %1", but the current setting is %2: training and comparison must be in the same coordinate frame; change it back or teach again</translation>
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
            <source>读模型失败：%1</source>
            <translation>Failed to read model: %1</translation>
        </message>
        <message>
            <source>训练文件夹里没有图片：%1</source>
            <translation>No images in the training folder: %1</translation>
        </message>
        <message>
            <source>文件夹里的图尺寸不一致：%1 是 %2×%3，前面的是 %4×%5</source>
            <translation>Images in the folder differ in size: %1 is %2×%3, the earlier ones are %4×%5</translation>
        </message>
        <message>
            <source>没有输入图：%1</source>
            <translation>No input image: %1</translation>
        </message>
        <message>
            <source>训练中途图幅变了（模型 %1×%2，本帧 %3×%4）：请先清空再重训</source>
            <translation>The image size changed in the middle of training (model %1×%2, this frame %3×%4): clear first, then retrain</translation>
        </message>
        <message>
            <source>还没有训练过任何一帧，无法完成训练：请先送 OK 件点「训练」</source>
            <translation>No frame has been trained yet, so training cannot be finished: feed in an OK part and click "Train" first</translation>
        </message>
        <message>
            <source>正在示教（已训 %1 帧）：请点「完成训练」</source>
            <translation>Teaching in progress (%1 frames trained): click "Finish training"</translation>
        </message>
        <message>
            <source>尚未示教：请先送 OK 件点「训练」，或填训练文件夹</source>
            <translation>Not taught yet: feed in an OK part and click "Train" first, or set the training folder</translation>
        </message>
        <message>
            <source>图幅与模型不符（模型 %1×%2，本帧 %3×%4）：差分模型与图幅死绑，换相机或加裁剪后必须重训——**不做自动缩放**，缩放后的比对结果量纲对、数值全错，比直接报错危险得多</source>
            <translation>The image size does not match the model (model %1×%2, this frame %3×%4): a variation model is tied to the image size, so you must retrain after changing the camera or adding a crop — **no automatic scaling**: after scaling, the comparison results would have the right units but completely wrong values, which is far more dangerous than an outright error</translation>
        </message>
        <message>
            <source>检测区域在图外或为空：请检查「检测区域」是否画在图上（按标准件坐标画）</source>
            <translation>The inspection region is outside the image or empty: check that "Inspection region" is drawn on the image (in golden-sample coordinates)</translation>
        </message>
        <message>
            <source>与标准件有差异：%1 处，总面积 %2、最大 %3</source>
            <translation>Differs from the golden sample: %1 regions, total area %2, largest %3</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::AlignAssembler</name>
        <message>
            <source>PLC 通道「%1」没有装配</source>
            <translation>PLC channel "%1" is not assembled</translation>
        </message>
        <message>
            <source>PLC 通道「%1」一次最多 %2 个字，这一笔要 %3 个</source>
            <translation>PLC channel "%1" takes at most %2 words per request; this one needs %3</translation>
        </message>
        <message>
            <source>对位工位 %1 的 engineOptions 不是对象</source>
            <translation>engineOptions of alignment workstation %1 is not an object</translation>
        </message>
        <message>
            <source>对位工位 %1 的 engineOptions.offsetIndexRule 只能是 bvSizeTCompare 或 acceptAsZeroGroup，现在是「%2」</source>
            <translation>engineOptions.offsetIndexRule of alignment workstation %1 must be bvSizeTCompare or acceptAsZeroGroup, got "%2"</translation>
        </message>
        <message>
            <source>对位工位 %1 的 engineOptions.%2 必须是 true / false</source>
            <translation>engineOptions.%2 of alignment workstation %1 must be true / false</translation>
        </message>
        <message>
            <source>对位位置端口已作废（上次停机时有对位线程卡死或被强制终止），需重启程序</source>
            <translation>The alignment position port is disabled (an alignment thread hung or was forcibly terminated at the last stop); restart the program</translation>
        </message>
        <message>
            <source>方案 align 段：%1</source>
            <translation>Solution align section: %1</translation>
        </message>
        <message>
            <source>对位工位 %1 位置 %2 的工位「%3」不是本机工位，对位只能用本机工位拍照</source>
            <translation>Station "%3" of alignment workstation %1 position %2 is not a local station; alignment can only take pictures with local stations</translation>
        </message>
        <message>
            <source>对位工位 %1 位置 %2 的工位「%3」是 %4 触发，对位位置工位必须是 Software 触发（由对位引擎独占触发）</source>
            <translation>Station "%3" of alignment workstation %1 position %2 uses %4 trigger; alignment position stations must use Software trigger (triggered by the alignment engine only)</translation>
        </message>
        <message>
            <source>对位工位 %1 位置 %2 的工位「%3」配了多帧采集，不能用作对位位置</source>
            <translation>Station "%3" of alignment workstation %1 position %2 has multi-frame capture and cannot be an alignment position</translation>
        </message>
        <message>
            <source>上次 BV 导入中断后的恢复失败：%1</source>
            <translation>Recovery after the interrupted BV import failed: %1</translation>
        </message>
        <message>
            <source>对位工位 %1 的 PLC 通道「%2」没有装配出来</source>
            <translation>PLC channel "%2" of alignment workstation %1 was not assembled</translation>
        </message>
        <message>
            <source>对位工位 %1 的 PLC 通道「%2」一次最多 %3 个字，读一次 BV 指令块要 %4 个字</source>
            <translation>PLC channel "%2" of alignment workstation %1 takes at most %3 words per request; reading the BV command block needs %4 words</translation>
        </message>
        <message>
            <source>对位工位 %1 的运行数据读不进来：%2</source>
            <translation>Runtime data of alignment workstation %1 cannot be loaded: %2</translation>
        </message>
        <message>
            <source>对位工位 %1 没有装配（配置错误，别的工位照常）：%2</source>
            <translation>Alignment workstation %1 not assembled (configuration error, other workstations run normally): %2</translation>
        </message>
        <message>
            <source>对位位置工位「%1」的相机 %2 同时喂给非位置工位「%3」：它的触发会与对位引擎抢同一台相机、触发出的帧会被当成定位图——对位位置工位的相机只能给对位位置工位用</source>
            <translation>Camera %2 of alignment position station "%1" also feeds non-position station "%3": its triggers would compete with the alignment engine for the same camera and its frames would be taken as locating images - cameras of alignment position stations may only feed alignment position stations</translation>
        </message>
        <message>
            <source>对位工位 %1 的品种 %2 的对位方式在位置 %3 要辅助点 %4，位置端口的辅助点掩码键「%5」不是定位节点「%6」（%7）的输出（运行期按掩码拦截会失效；不用就把键留空）</source>
            <translation>Alignment workstation %1: the alignment method of product(s) %2 needs auxiliary point(s) %4 at position %3, but the position port's auxiliary mask key "%5" is not an output of locating node "%6" (%7) (the runtime mask check would silently not work; leave the key empty if not used)</translation>
        </message>
        <message>
            <source>无辅助点</source>
            <translation>no auxiliary points</translation>
        </message>
        <message>
            <source>对位工位 %1 的品种 %2 的对位方式在位置 %3 要辅助点 %4（辅助点重构 / 辅助边 / 权重圆心），但位置 %3 的定位节点「%5」（%6）不输出「%7」</source>
            <translation>The alignment method of product %2 at alignment workstation %1 needs auxiliary points %4 at position %3 (auxiliary-point reconstruction / auxiliary edge / weighted circle center), but the locate node "%5" (%6) at position %3 does not output "%7"</translation>
        </message>
        <message>
            <source>对位工位 %1 的品种 %2 的对位方式在位置 %3 要辅助点 %4（辅助点重构 / 辅助边 / 权重圆心），但位置 %3 的定位节点「%5」（BV 粗定位：%6）只出 %7，缺 %8——该位置拍照会回失败 3003（采集失败，端口按辅助点掩码拦下）</source>
            <translation>Alignment mode of product %2 on alignment workstation %1 needs auxiliary points %4 at position %3 (auxiliary reconstruction / auxiliary edge / weighted circle center), but locate node "%5" at position %3 (BV coarse locate: %6) only outputs %7, missing %8 — grabbing at that position will reply failure 3003 (grab failed, the port blocks it by the auxiliary mask)</translation>
        </message>
        <message>
            <source>位置 %1 的工位「%2」里各定位节点的取图变换不一致（%3）——取图变换是位置级的，同一位置的目标 / 对象 / 标定 / 虚拟对象节点要一样（编辑区改一个会同步其余）</source>
            <translation>Image transforms of the locate nodes in station "%2" at position %1 are inconsistent (%3) — the image transform is per position; target / object / calibration / virtual object nodes at the same position must match (changing one in the editor syncs the rest)</translation>
        </message>
        <message>
            <source>对位没有按当前装配重建（上一次重装在对位接线之前失败），请修正方案后重新应用</source>
            <translation>Alignment was not rebuilt for the current assembly (the last rebuild failed before the alignment wiring); fix the solution and apply it again</translation>
        </message>
        <message>
            <source>对位工位 %1 的 PLC 通道不在当前装配里</source>
            <translation>The PLC channel of alignment workstation %1 is not in the current assembly</translation>
        </message>
        <message>
            <source>对位工位 %1 启动失败：%2</source>
            <translation>Alignment workstation %1 failed to start: %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::AlignImport</name>
        <message>
            <source>没有加载 BV 粗定位插件</source>
            <translation>The BV rough-locate plugin is not loaded</translation>
        </message>
        <message>
            <source>BV 粗定位节点拒收这份模板：%1</source>
            <translation>The BV rough-locate node rejected this template: %1</translation>
        </message>
        <message>
            <source>重训失败：%1</source>
            <translation>Retraining failed: %1</translation>
        </message>
        <message>
            <source>回滚时删不掉新资产 %1</source>
            <translation>Rollback could not delete the new asset %1</translation>
        </message>
        <message>
            <source>水平</source>
            <translation>horizontal</translation>
        </message>
        <message>
            <source>垂直</source>
            <translation>perpendicular</translation>
        </message>
        <message>
            <source>水平 + 垂直</source>
            <translation>horizontal + vertical</translation>
        </message>
        <message>
            <source>关</source>
            <translation>off</translation>
        </message>
        <message>
            <source>Gamma 关</source>
            <translation>Gamma off</translation>
        </message>
        <message>
            <source>旋转 %1° / 镜像 %2 / 预处理 %3 / %4</source>
            <translation>rotation %1° / mirror %2 / preprocessing %3 / %4</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>没有方案，无法导入</source>
            <translation>No solution; cannot import</translation>
        </message>
        <message>
            <source>没有加载 BV 粗定位或图像源插件，无法生成位置工位</source>
            <translation>The BV rough-locate or image-source plugin is not loaded; cannot create position stations</translation>
        </message>
        <message>
            <source>导入器给的工位数 %1 与运行数据份数 %2 不等</source>
            <translation>The importer returned %1 workstations but %2 runtime data sets</translation>
        </message>
        <message>
            <source>相机 %1 没有可用的 DeviceID：按占位序列号建了相机「%2」，装配时会报打不开，请在设备窗口改成实机序列号</source>
            <translation>Camera %1 has no usable DeviceID: created camera "%2" with a placeholder serial; assembly will report it cannot be opened — set the real serial in the device window</translation>
        </message>
        <message>
            <source>相机 %1 的型号 %2 不是海康 MV- 前缀：品牌按海康填写（P1 只有海康相机插件），请在设备窗口核对</source>
            <translation>Camera %1 model %2 does not have the Hikvision MV- prefix: brand set to Hik (P1 only has the Hikvision camera plugin); check it in the device window</translation>
        </message>
        <message>
            <source>位置 %1 的软件 Gamma「%2」不在 [0,10]，按 1（不变换）</source>
            <translation>Position %1 software gamma "%2" is outside [0,10]; using 1 (no change)</translation>
        </message>
        <message>
            <source>开了「搜索切曝光」且预处理与 Gamma 都与位置 %1 相同（BV 不比旋转 / 镜像）</source>
            <translation>"Search shutter" is on and preprocessing and Gamma both match position %1 (BV does not compare rotation / mirror)</translation>
        </message>
        <message>
            <source>没开「搜索切曝光」</source>
            <translation>"Search shutter" is off</translation>
        </message>
        <message>
            <source>位置 %1 与位置 %2 共用相机 %3，%4：BV 里位置 %1 直接用位置 %2 变换好的图——位置 %1 自己的取图变换（%5）被忽略，按位置 %2 的（%6）导入（差异登记表 D-183）；要各用各的，导入时打开修正开关「共用相机的位置各用自己的取图变换」，并重训模板、重做标定</source>
            <translation>Positions %1 and %2 share camera %3; %4: in BV, position %1 takes the image already transformed for position %2 — position %1's own image transfer (%5) is ignored and position %2's (%6) is imported instead (deviation register D-183). To give each position its own, turn on the import correction switch "shared-camera positions use their own image transfer", then retrain the templates and redo the calibration</translation>
        </message>
        <message>
            <source>位置 %1 与位置 %2 共用相机 %3，%4：修正开关打开，位置 %1 按自己的取图变换（%5）导入；BV 里它沿用位置 %2 的（%6）——从 BV 导入的模板图与标定都在位置 %2 的变换坐标系里，须重训模板、重做标定（差异登记表 D-183）</source>
            <translation>Positions %1 and %2 share camera %3; %4: the correction switch is on, so position %1 is imported with its own image transfer (%5); in BV it uses position %2's (%6) — the template images and calibration imported from BV are in position %2's transformed coordinates, so retrain the templates and redo the calibration (deviation register D-183)</translation>
        </message>
        <message>
            <source>模板不可用，不装进位置工位：%1</source>
            <translation>Template unusable, not loaded into the position station: %1</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>%1：照装进位置工位，节点运行时按未训练报错，请在画布上换训练图后重训</source>
            <translation>%1: loaded into the position station anyway; the node will report untrained at run time — replace the training image on the canvas and retrain</translation>
        </message>
        <message>
            <source>模板训练图读不出来：%1</source>
            <translation>Cannot read the template training image: %1</translation>
        </message>
        <message>
            <source>模板训练图拷不进旁路目录：%1 → %2</source>
            <translation>Could not copy the template training image into the staging folder: %1 → %2</translation>
        </message>
        <message>
            <source>工位 %1 位置 %2 的「%3」节点参数被拒：%4</source>
            <translation>Workstation %1 position %2: parameters of node "%3" were rejected: %4</translation>
        </message>
        <message>
            <source>工位 %1 位置 %2 的定位模板一个都不可用：%3</source>
            <translation>Workstation %1 position %2: none of the locating templates is usable: %3</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>位置 %1 没有目标 / 对象 / 标定模板：位置工位只有图像源，对应的拍照 / 标定指令会报定位工具无效</source>
            <translation>Position %1 has no target / object / calibration template: the position station only has an image source; the matching snap / calibration commands will report an invalid locating tool</translation>
        </message>
        <message>
            <source>工具类型 %1：BV 粗定位节点复刻 101 / 102 / 103 / 104 / 105 / 302，这一种属 P3 以后，不导入</source>
            <translation>Tool type %1: the BV rough search node replicates 101 / 102 / 103 / 104 / 105 / 302; this type comes in P3 or later and is not imported</translation>
        </message>
        <message>
            <source>位置 %1 的 CamDisp %2「%3」不是整数</source>
            <translation>Position %1: CamDisp %2 "%3" is not an integer</translation>
        </message>
        <message>
            <source>位置 %1 的 CamDisp R「%2」不是 0..3：照 BV 按 0°（不旋转）</source>
            <translation>Position %1: CamDisp R "%2" is not in 0..3; treated as 0 degrees (no rotation), as BV does</translation>
        </message>
        <message>
            <source>位置 %1 的 CamDisp MorphType「%2」不是 0..7：BV 不做任何预处理，按关导入</source>
            <translation>Position %1: CamDisp MorphType "%2" is not in 0..7; BV applies no preprocessing, imported as off</translation>
        </message>
        <message>
            <source>位置 %1 的 CamDisp MorphStructType「%2」是负数：BV 把非法结构元传进闭源库（行为未定义），按 1×3 横线导入</source>
            <translation>Position %1: CamDisp MorphStructType "%2" is negative; BV passes the invalid structuring element to its closed-source library (undefined behavior), imported as a 1x3 horizontal line</translation>
        </message>
        <message>
            <source>位置 %1 的 CamDisp %2「%3」超出 [%4, %5]（自定义核开着：预处理 + 腐蚀 / 膨胀 + 结构元 6）</source>
            <translation>Position %1: CamDisp %2 "%3" is outside [%4, %5] (custom kernel in use: preprocessing + erosion / dilation + structuring element 6)</translation>
        </message>
        <message>
            <source>无</source>
            <translation>none</translation>
        </message>
        <message>
            <source>%1 模板 %2 份没装进位置工位（关联标定归 P6、检测归 P5）</source>
            <translation>%1 templates: %2 not installed into position workstations (calibration association is P6, inspection is P5)</translation>
        </message>
        <message>
            <source>工位 %1：%2</source>
            <translation>Workstation %1: %2</translation>
        </message>
        <message>
            <source>品种 %1 位置 %2 的标定模板 0 不可用：标定指令（FCLB）只用模板 0，候补模板帮不上——这个品种不装标定模板，切到它标定这个位置时报标定模板无效</source>
            <translation>Calibration template 0 of product %1 at position %2 is unusable: the calibration command (FCLB) only uses template 0 and candidates cannot help — no calibration template is loaded for this product; calibrating this position after switching to it reports an invalid calibration template</translation>
        </message>
        <message>
            <source>品种 %1 的标定模板 0 不可用（FCLB 只用模板 0）</source>
            <translation>Calibration template 0 of product %1 is unusable (FCLB only uses template 0)</translation>
        </message>
        <message>
            <source>品种 %1 位置 %2 的虚拟对象模板 0 不可用：虚拟对象示教只用模板 0，候补模板帮不上——这个品种不装虚拟对象模板，切到它拍虚拟对象时报虚拟对象定位工具无效</source>
            <translation>Virtual object template 0 of product %1 position %2 is unusable: virtual object teaching uses template 0 only and candidate templates cannot help - no virtual object template is installed for this product; snapping the virtual object after switching to it reports the virtual object search tool as invalid</translation>
        </message>
        <message>
            <source>品种 %1 的虚拟对象模板 0 不可用（示教只用模板 0）</source>
            <translation>Virtual object template 0 of product %1 is unusable (teaching only uses template 0)</translation>
        </message>
        <message>
            <source>品种 %1 位置 %2 的「%3」模板 0 不可用：只能靠候补模板定位</source>
            <translation>Template 0 of "%3" for product %1 at position %2 is unusable: locating relies on the candidate templates only</translation>
        </message>
        <message>
            <source>位置 %1 的「%2」装了品种 %3 的模板（按当前品种选用；其余品种在这里没有模板，拍照 / 标定报未训练，BV 同样无效）</source>
            <translation>"%2" at position %1 holds the templates of products %3 (chosen by the current product; other products have no template here, so snap / calibration reports untrained, the same as BV)</translation>
        </message>
        <message>
            <source>无辅助点</source>
            <translation>no auxiliary points</translation>
        </message>
        <message>
            <source>品种 %1 的对位方式在位置 %2 要辅助点 %3（辅助点重构 / 辅助边 / 权重圆心），「%4」的模板（%5）只出 %6：对位装配会点名拒绝，改求解方式或换成出得了这些辅助点的定位工具（102 / 103 / 105 / 302）</source>
            <translation>Product %1 needs auxiliary points %3 at position %2 (aux reconstruction / aux edge / weighted center), but the templates of "%4" (%5) only output %6: alignment assembly will reject it; change the solve mode or use a locate tool that outputs these points (102 / 103 / 105 / 302)</translation>
        </message>
        <message>
            <source>生成位置工位 %1 个（装了品种 %2 的模板，画布上的顶层模板取品种 %3）；模板由 Model.bmp 在 HALCON 重训（Model.pts / Model.ptq 不导入），某个品种第一次被用到时才在节点里训练</source>
            <translation>Generated %1 position station(s) (templates of products %2 loaded; the top-level template on the canvas is taken from product %3); templates are retrained in HALCON from Model.bmp (Model.pts / Model.ptq are not imported), and a product's templates are trained in the node the first time that product is used</translation>
        </message>
        <message>
            <source>方案里已有同名工位（上一次导入生成的），整个换成这次生成的位置工位</source>
            <translation>The solution already has a station with this name (generated by the previous import); it is replaced entirely by the newly generated position station</translation>
        </message>
        <message>
            <source>方案里已有同名工位，但不是导入生成的：整个换成导入生成的位置工位，原来的流程不保留</source>
            <translation>The solution already has a station with this name that was not generated by an import: it is replaced entirely by the generated position station and its original flow is not kept</translation>
        </message>
        <message>
            <source>上一次导入生成的位置工位这次不再用，从方案里删掉</source>
            <translation>Position station generated by the previous import is no longer used; removed from the solution</translation>
        </message>
        <message>
            <source>上一次对位配置引用过这个工位，但它不是导入生成的：保留在方案里（对位不再用它），不要了请在编辑器里删</source>
            <translation>The previous alignment configuration referenced this station, but it was not generated by an import: it is kept in the solution (alignment no longer uses it); delete it in the editor if no longer needed</translation>
        </message>
        <message>
            <source>上一次对位配置的 PLC 通道这次不再用，从方案里删掉</source>
            <translation>PLC channel of the previous alignment configuration is no longer used; removed from the solution</translation>
        </message>
        <message>
            <source>生成的 align 段读不回来：%1</source>
            <translation>The generated align section cannot be read back: %1</translation>
        </message>
        <message>
            <source>生成的位置工位 %1 流程不合法：%2</source>
            <translation>The flow of generated position station %1 is invalid: %2</translation>
        </message>
        <message>
            <source>相机 %1 既给位置工位 %2 又给工位 %3：对位位置工位的相机只能给位置工位用，先在设备窗口改绑或用相机映射另指一台</source>
            <translation>Camera %1 feeds both position station %2 and station %3: an alignment position station's camera may only feed position stations — rebind it in the device window or map another camera</translation>
        </message>
        <message>
            <source>生成的方案读不回来：%1</source>
            <translation>The generated solution cannot be read back: %1</translation>
        </message>
        <message>
            <source>资产 %1 已存在，内容却与文件名里的摘要不符（被手工改过？）：不覆盖。先把它移走再导入</source>
            <translation>Asset %1 already exists but its content does not match the digest in its file name (edited by hand?): it is not overwritten. Move it away, then import again</translation>
        </message>
        <message>
            <source>上一次导入留下的旁路目录删不掉：%1</source>
            <translation>Cannot delete the staging folder left by a previous import: %1</translation>
        </message>
        <message>
            <source>（对位引擎没能按原样起回来：%1）</source>
            <translation> (the alignment engines could not be restarted as before: %1)</translation>
        </message>
        <message>
            <source>资产放不到 %1（文件被占用或没有写权限），已退回%2</source>
            <translation>Cannot place asset %1 (file in use or no write permission); rolled back%2</translation>
        </message>
        <message>
            <source>运行数据落盘失败：%1%2</source>
            <translation>Writing runtime data failed: %1%2</translation>
        </message>
        <message>
            <source>工位 %1 的运行数据重新加载失败：%2</source>
            <translation>Reloading runtime data of workstation %1 failed: %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::AlignProductOps</name>
        <message>
            <source>%1 / %2</source>
            <translation>%1 / %2</translation>
        </message>
        <message>
            <source>%1 不是 BV 粗定位节点，模板不分品种，没动</source>
            <translation>%1 is not a BV rough locate node; its template is not per product, left unchanged</translation>
        </message>
        <message>
            <source>%1 不分品种（各品种共用一套模板），没动</source>
            <translation>%1 is not per product (all products share one template set), left unchanged</translation>
        </message>
        <message>
            <source>%1：品种 %2 → %3 的模板没拷成：%4</source>
            <translation>%1: templates of product %2 → %3 not copied: %4</translation>
        </message>
        <message>
            <source>%1：品种 %2 的模板没清成：%3</source>
            <translation>%1: templates of product %2 were not cleared: %3</translation>
        </message>
        <message>
            <source>%1：品种 %2 是这个节点唯一的品种模板，换成了一份没有训练图的占位（节点仍按品种；这个品种之后报未训练，同 BV 删模板）</source>
            <translation>%1: product %2 was the only per-product template of this node; replaced it with a placeholder that has no training image (the node stays per-product; this product now reports untrained, as BV does after deleting its templates)</translation>
        </message>
        <message>
            <source>%1：品种 %2 的模板没删成：%3</source>
            <translation>%1: templates of product %2 not deleted: %3</translation>
        </message>
        <message>
            <source>工位 %1 没应用上：%2</source>
            <translation>Station %1 did not apply: %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::AlignWiring</name>
        <message>
            <source>对位工位 %1 没有装配好（方案里没有它，或装配失败）</source>
            <translation>Alignment workstation %1 is not assembled (not in the solution, or assembly failed)</translation>
        </message>
        <message>
            <source>对位工位 %1 补齐品种到 %2 个失败：%3</source>
            <translation>Alignment workstation %1: failed to extend the product table to %2 products: %3</translation>
        </message>
        <message>
            <source>对位工位 %1 没有装配：%2</source>
            <translation>Alignment workstation %1 not assembled: %2</translation>
        </message>
        <message>
            <source>取消了导入</source>
            <translation>Import cancelled</translation>
        </message>
        <message>
            <source>导入已生效，但方案没能立即存进文件：%1（关窗时会再存一次）</source>
            <translation>The import took effect, but the solution could not be saved to file right away: %1 (it will be saved again when the window closes)</translation>
        </message>
        <message>
            <source>导入已写进方案，但没接重装：重启程序后生效</source>
            <translation>The import was written into the solution, but no rebuild is connected: it takes effect after restarting the program</translation>
        </message>
        <message>
            <source>导入已写进方案，但按新方案重装失败：%1（改正后在编辑器里应用一次或重启程序）</source>
            <translation>The import was written into the solution, but rebuilding with the new solution failed: %1 (fix it, then apply once in the editor or restart the program)</translation>
        </message>
        <message>
            <source>导入后对位引擎没能起来（产线照常运行）：%1</source>
            <translation>The alignment engine could not start after the import (the line keeps running): %1</translation>
        </message>
        <message>
            <source>没有装配好的对位工位：先在「工位」页配好（或导入 BV 配置），看结构页与日志里的装配原因</source>
            <translation>No alignment workstation is assembled: configure one on the "Workstation" page first (or import a BV configuration); see the structure page and the log for the assembly error</translation>
        </message>
        <message>
            <source>产线没有在运行：对位引擎随产线起停，先在顶栏启动产线</source>
            <translation>The line is not running: alignment engines start and stop with the line; start the line from the top bar first</translation>
        </message>
        <message>
            <source>通道「%1」不在当前装配里</source>
            <translation>Channel "%1" is not in the current assembly</translation>
        </message>
        <message>
            <source>没有装配：方案里有这个工位，但对位装配没有成功（原因见结构页与日志）</source>
            <translation>Not assembled: this workstation is in the solution, but alignment assembly failed (see the structure page and the log)</translation>
        </message>
        <message>
            <source>没有装配（配置错误，别的工位照常）：%1</source>
            <translation>Not assembled (configuration error, other workstations run normally): %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::AssemblerPositionPort</name>
        <message>
            <source>位置工位正在重装，暂时不能拍照</source>
            <translation>Position stations are being reassembled; cannot take pictures now</translation>
        </message>
        <message>
            <source>产线没在运行或位置工位正在重装</source>
            <translation>The line is not running or position stations are being reassembled</translation>
        </message>
        <message>
            <source>位置工位「%1」不在本机装配里</source>
            <translation>Position station "%1" is not assembled on this machine</translation>
        </message>
        <message>
            <source>位置工位「%1」没在运行</source>
            <translation>Position station "%1" is not running</translation>
        </message>
        <message>
            <source>位置工位「%1」是 %2 触发，对位只支持软触发 / IO 触发</source>
            <translation>Position station "%1" uses %2 trigger; alignment supports only software / IO trigger</translation>
        </message>
        <message>
            <source>位置工位「%1」的相机 %2 正在预览</source>
            <translation>Camera %2 of position station "%1" is previewing</translation>
        </message>
        <message>
            <source>停止运行，取图中止</source>
            <translation>Stopped; image acquisition aborted</translation>
        </message>
        <message>
            <source>位置工位正在重装，取图中止</source>
            <translation>Position stations are being reassembled; image acquisition aborted</translation>
        </message>
        <message>
            <source>产线没在运行或位置工位正在重装，取图中止</source>
            <translation>The line is not running or position stations are being reassembled; image acquisition aborted</translation>
        </message>
        <message>
            <source>同一次采图里先丢帧的位置没拿到帧，这一位置没有拍</source>
            <translation>A position that drops a frame first in the same acquisition got no frame; this position was not taken</translation>
        </message>
        <message>
            <source>位置 %1 没有映射位置工位</source>
            <translation>Position %1 is not mapped to a position station</translation>
        </message>
        <message>
            <source>位置 %1 的工位「%2」不在本机装配里</source>
            <translation>Station "%2" of position %1 is not assembled on this machine</translation>
        </message>
        <message>
            <source>位置 %1 的工位「%2」里没有定位节点「%3」</source>
            <translation>Station "%2" of position %1 has no locating node "%3"</translation>
        </message>
        <message>
            <source>位置 %1 的工位「%2」没在运行</source>
            <translation>Station "%2" of position %1 is not running</translation>
        </message>
        <message>
            <source>位置 %1 的定位节点「%2」：%3</source>
            <translation>Locating node "%2" of position %1: %3</translation>
        </message>
        <message>
            <source>位置 %1 与同工位的另一个位置要求的临时参数冲突</source>
            <translation>Position %1 requires temporary parameters that conflict with another position on the same station</translation>
        </message>
        <message>
            <source>相机 %1 正在预览（检测取流已摘下）</source>
            <translation>Camera %1 is previewing (inspection grabbing is detached)</translation>
        </message>
        <message>
            <source>停止运行或正在重装，没有触发相机 %1</source>
            <translation>Stopped or reassembling; camera %1 was not triggered</translation>
        </message>
        <message>
            <source>相机 %1 的控制锁 %2 ms 内拿不到（正在重连）</source>
            <translation>Control lock of camera %1 not acquired within %2 ms (reconnecting)</translation>
        </message>
        <message>
            <source>工位「%1」的图像来源没有出帧</source>
            <translation>The image source of station "%1" produced no frame</translation>
        </message>
        <message>
            <source>等 %1 ms 仍没有回复</source>
            <translation>No reply after waiting %1 ms</translation>
        </message>
        <message>
            <source>位置 %1 的定位节点「%2」这一拍只出了辅助点 %3，对位方式要 %4（品种模板的工具类型 / 输出模式出不了）</source>
            <translation>The locate node "%2" at position %1 output only auxiliary points %3 this shot, but the solve mode needs %4 (the product template's tool type / output mode cannot provide them)</translation>
        </message>
        <message>
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
        <message>
            <source>定位节点「%1」这一轮没有运行（被中止或上游失败）</source>
            <translation>Locating node "%1" did not run this round (aborted or upstream failed)</translation>
        </message>
        <message>
            <source>定位节点「%1」没有找到 Mark</source>
            <translation>Locating node "%1" found no mark</translation>
        </message>
        <message>
            <source>位置 %1：%2</source>
            <translation>Position %1: %2</translation>
        </message>
        <message>
            <source>定位节点「%1」的品种模板里没有品种 %2</source>
            <translation>The product templates of locating node "%1" do not include product %2</translation>
        </message>
        <message>
            <source>定位节点「%1」不支持候补模板（没有参数 %2 / %3），这一拍要搜模板 %4..%5</source>
            <translation>Locating node "%1" does not support candidate templates (no parameter %2 / %3); this shot needs templates %4..%5</translation>
        </message>
        <message>
            <source>定位节点「%1」不支持软件 Gamma（没有参数 %2）</source>
            <translation>Locating node "%1" does not support software gamma (no parameter %2)</translation>
        </message>
        <message>
            <source>对位方式要辅助点 %1（辅助点重构 / 辅助边 / 权重圆心），节点类型 %2 不输出「%3」</source>
            <translation>The alignment method needs auxiliary points %1 (auxiliary-point reconstruction / auxiliary edge / weighted circle center); node type %2 does not output "%3"</translation>
        </message>
        <message>
            <source>位置工位正在重装，没有切曝光</source>
            <translation>Position stations are being reassembled; exposure not switched</translation>
        </message>
        <message>
            <source>产线没在运行或位置工位正在重装，没有切曝光</source>
            <translation>The line is not running or position stations are being reassembled; exposure not switched</translation>
        </message>
        <message>
            <source>停止运行，没有切增益</source>
            <translation>Stopped; gain was not switched</translation>
        </message>
        <message>
            <source>相机 %1 的 %2 读回来不是数值</source>
            <translation>%2 read back from camera %1 is not a number</translation>
        </message>
        <message>
            <source>位置工位正在重装，拿不到图像尺寸</source>
            <translation>Position stations are being reassembled; image size unavailable</translation>
        </message>
        <message>
            <source>位置工位「%1」还没拍过图，相机也报不出图像尺寸</source>
            <translation>Position station "%1" has not taken a picture yet and the camera does not report the image size</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::BvTemplateWiring</name>
        <message>
            <source>精定位参数解析不出结果</source>
            <translation>Fine-locate parameters could not be parsed</translation>
        </message>
        <message>
            <source>品种 %1 的对位方式在位置 %2 要辅助点 %3，这个节点的模板（%4）只出 %5——产线拍照会报缺辅助点</source>
            <translation>Product %1's alignment mode needs auxiliary points %3 at position %2, but this node's templates (%4) only output %5 - the line will report missing auxiliary points</translation>
        </message>
        <message>
            <source>无辅助点</source>
            <translation>no auxiliary points</translation>
        </message>
        <message>
            <source>取图变换失败：%1</source>
            <translation>Image transfer failed: %1</translation>
        </message>
    </context>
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
        <name>quartz::app::ManualPickBroker</name>
        <message>
            <source>运行画面不在（没有主窗口或正在退出）</source>
            <translation>The run screen is not available (no main window, or exiting)</translation>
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
        <name>quartz::app::QuartzApplication</name>
        <message>
            <source>界面事件处理漏出异常（%1，事件类型 %2）：%3</source>
            <translation>An exception escaped UI event handling (%1, event type %2): %3</translation>
        </message>
        <message>
            <source>未知异常</source>
            <translation>unknown exception</translation>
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
            <source>装配工位 %1 只能软触发或 IO 触发（动作由触发中枢下发）</source>
            <translation>Assembly station %1 must use software or IO trigger (actions come from the trigger hub)</translation>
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
        <message>
            <source>相机 %1 的控制锁 %2 ms 内拿不到（正在重连、起停或预览切换）</source>
            <translation>Camera %1 control lock not acquired within %2 ms (reconnecting, starting/stopping or switching preview)</translation>
        </message>
        <message>
            <source>相机 %1 的控制锁 %2 ms 内拿不到（正在重连、起停或预览切换），这次不触发</source>
            <translation>Camera %1 control lock not acquired within %2 ms (reconnecting, starting/stopping or switching preview); trigger skipped</translation>
        </message>
        <message>
            <source>相机 %1 正在预览（检测取流已摘下），先停预览再触发</source>
            <translation>Camera %1 is previewing (inspection grab detached); stop the preview before triggering</translation>
        </message>
        <message>
            <source>相机 %1 没有消费它的工位，触发出来的帧没人收</source>
            <translation>Camera %1 has no consuming station; a triggered frame would not be received</translation>
        </message>
        <message>
            <source>相机 %1 的工位是 %2 触发，不接受软触发</source>
            <translation>Camera %1 stations use %2 trigger; software trigger not accepted</translation>
        </message>
        <message>
            <source>相机 %1 拒绝软触发（没在取流或相机报错）</source>
            <translation>Camera %1 rejected the software trigger (not grabbing or camera error)</translation>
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
            <source>装配工位准备失败：%1</source>
            <translation>Failed to prepare the assembly stations: %1</translation>
        </message>
        <message>
            <source>方案装配失败：%1</source>
            <translation>Recipe assembly failed: %1</translation>
        </message>
        <message>
            <source>主从装配失败：%1</source>
            <translation>Master/slave assembly failed: %1</translation>
        </message>
        <message>
            <source>对位装配失败：%1</source>
            <translation>Alignment assembly failed: %1</translation>
        </message>
        <message>
            <source>对位装配失败：工位「%1」既是对位位置工位、又由主从件号源驱动</source>
            <translation>Alignment assembly failed: station "%1" is an alignment position station and is also driven by the master/slave part source</translation>
        </message>
        <message>
            <source>装配工位装配失败：%1</source>
            <translation>Failed to set up the assembly stations: %1</translation>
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
            <source>装配工位启动失败：%1</source>
            <translation>Failed to start the assembly stations: %1</translation>
        </message>
        <message>
            <source>对位引擎启动失败：%1</source>
            <translation>Alignment engine failed to start: %1</translation>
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
            <source>界面</source>
            <translation>Layout</translation>
        </message>
        <message>
            <source>用户表</source>
            <translation>User table</translation>
        </message>
        <message>
            <source>用户表读不出，已按备份恢复（详见日志）</source>
            <translation>The user table could not be read and was restored from the backup (see the log)</translation>
        </message>
        <message>
            <source>用户表与备份都读不出：暂时无法登录，产线照常以操作员运行，请管理员处理（详见日志）</source>
            <translation>Neither the user table nor its backup can be read: login is unavailable for now and the line keeps running as operator; ask an administrator to fix it (see the log)</translation>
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
            <source>编辑区有没生效的改动、选了「取消」：导入没做</source>
            <translation>The editor has changes that did not take effect and "Cancel" was chosen: import not performed</translation>
        </message>
        <message>
            <source>BV 导入</source>
            <translation>BV import</translation>
        </message>
        <message>
            <source>装配工位「%1」没装配上（启动一次或重装之后再试）</source>
            <translation>Assembly station "%1" is not assembled (start or rebuild once, then try again)</translation>
        </message>
        <message>
            <source>拍照位置表改了：位置工位已按新表增删，编辑区按新主干重读</source>
            <translation>Capture position table changed: position stations were added/removed per the new table, and the editor reloaded the new trunk</translation>
        </message>
        <message>
            <source>复制品种 %1 → %2</source>
            <translation>Copy product %1 → %2</translation>
        </message>
        <message>
            <source>清空品种 %1</source>
            <translation>Clear product %1</translation>
        </message>
        <message>
            <source>PLC %1（%2）：定位模板已同步 %3 个节点</source>
            <translation>PLC %1 (%2): locate templates synchronized on %3 node(s)</translation>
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
            <source>%1（文件版本 %2，%3）</source>
            <translation>%1 (file version %2, %3)</translation>
        </message>
        <message>
            <source>XL 版</source>
            <translation>XL edition</translation>
        </message>
        <message>
            <source>标准版</source>
            <translation>standard edition</translation>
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
            <source>HALCON 授权：%1</source>
            <translation>HALCON license: %1</translation>
        </message>
        <message>
            <source>HALCON 库：%1</source>
            <translation>HALCON library: %1</translation>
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
        <name>quartz::ui::AlignCalibRows</name>
        <message>
            <source>0 九宫格方向</source>
            <translation>0 Grid direction</translation>
        </message>
        <message>
            <source>1 角度先顺后逆</source>
            <translation>1 Angle: CW then CCW</translation>
        </message>
        <message>
            <source>2 X 步长一致</source>
            <translation>2 X step consistency</translation>
        </message>
        <message>
            <source>%1 ~ %2 px</source>
            <translation>%1 ~ %2 px</translation>
        </message>
        <message>
            <source>3 Y 步长一致</source>
            <translation>3 Y step consistency</translation>
        </message>
        <message>
            <source>4 对角距离</source>
            <translation>4 Diagonal distances</translation>
        </message>
        <message>
            <source>弦夹角 %1°</source>
            <translation>Chord angle %1°</translation>
        </message>
        <message>
            <source>弦夹角没算</source>
            <translation>Chord angle not computed</translation>
        </message>
        <message>
            <source>5 D 走位</source>
            <translation>5 D moves</translation>
        </message>
        <message>
            <source>极差 %1 px；%2</source>
            <translation>Range %1 px; %2</translation>
        </message>
        <message>
            <source>6 起终点</source>
            <translation>6 Start / end</translation>
        </message>
        <message>
            <source>|Δx| %1、|Δy| %2 px</source>
            <translation>|Δx| %1, |Δy| %2 px</translation>
        </message>
        <message>
            <source>图像 %1 对 步长 %2</source>
            <translation>Image %1 vs step %2</translation>
        </message>
        <message>
            <source>算不出（—）</source>
            <translation>Not computable (—)</translation>
        </message>
        <message>
            <source>7 XY 步长比</source>
            <translation>7 XY step ratio</translation>
        </message>
        <message>
            <source>8 像素范围</source>
            <translation>8 Pixel range</translation>
        </message>
        <message>
            <source>9 比例 h0/h4</source>
            <translation>9 Scale h0/h4</translation>
        </message>
        <message>
            <source>13 旋转中心误差</source>
            <translation>13 Rotation center error</translation>
        </message>
        <message>
            <source>14 像素分辨率</source>
            <translation>14 Pixel resolution</translation>
        </message>
        <message>
            <source>15 轴夹角</source>
            <translation>15 Axis angle</translation>
        </message>
        <message>
            <source>%1 rad（理想 1.5708）</source>
            <translation>%1 rad (ideal 1.5708)</translation>
        </message>
        <message>
            <source>没有图像尺寸，不算</source>
            <translation>No image size, not computed</translation>
        </message>
        <message>
            <source>16 视野</source>
            <translation>16 Field of view</translation>
        </message>
        <message>
            <source>没有标定信息</source>
            <translation>No calibration info</translation>
        </message>
        <message>
            <source>① 九宫格起步方向</source>
            <translation>① Grid start direction</translation>
        </message>
        <message>
            <source>② 走位范围占视野</source>
            <translation>② Move range vs field of view</translation>
        </message>
        <message>
            <source>X %1%、Y %2%</source>
            <translation>X %1%, Y %2%</translation>
        </message>
        <message>
            <source>没有图像尺寸，不查</source>
            <translation>No image size, not checked</translation>
        </message>
        <message>
            <source>③ 首尾点距离</source>
            <translation>③ Start-end distance</translation>
        </message>
        <message>
            <source>不查</source>
            <translation>No check</translation>
        </message>
        <message>
            <source>④ 九宫格步长一致</source>
            <translation>④ Grid step consistency</translation>
        </message>
        <message>
            <source>X %1、Y %2 px</source>
            <translation>X %1, Y %2 px</translation>
        </message>
        <message>
            <source>a1 %1°、a2 %2°</source>
            <translation>a1 %1°, a2 %2°</translation>
        </message>
        <message>
            <source>（旋转方向错）</source>
            <translation> (wrong rotation direction)</translation>
        </message>
        <message>
            <source>（与标定参数差超过 0.2°）</source>
            <translation> (differs from calibration parameter by more than 0.2°)</translation>
        </message>
        <message>
            <source>⑤ 旋转</source>
            <translation>⑤ Rotation</translation>
        </message>
        <message>
            <source>三个旋转点共线，不查</source>
            <translation>The three rotation points are collinear, not checked</translation>
        </message>
        <message>
            <source>诊断结论</source>
            <translation>Diagnosis result</translation>
        </message>
        <message>
            <source>共发现 %1 项异常</source>
            <translation>%1 problem(s) found</translation>
        </message>
        <message>
            <source>槽 %1</source>
            <translation>Slot %1</translation>
        </message>
        <message>
            <source>位置 %1</source>
            <translation>Position %1</translation>
        </message>
        <message>
            <source>位置 %1（扩展 %2）</source>
            <translation>Position %1 (extension %2)</translation>
        </message>
        <message>
            <source>没有这个品种的标定数据</source>
            <translation>No calibration data for this product</translation>
        </message>
        <message>
            <source>这个品种还没有标定（PLC 发 FCLB 标定完成后，这里显示 H、旋转中心与评价）</source>
            <translation>This product is not calibrated yet (after the PLC sends FCLB and calibration completes, H, rotation center and evaluation are shown here)</translation>
        </message>
        <message>
            <source>已标定 %1 / %2 个槽</source>
            <translation>Calibrated %1 / %2 slots</translation>
        </message>
        <message>
            <source>槽</source>
            <translation>Slot</translation>
        </message>
        <message>
            <source>没有槽 %1（这份标定共 %2 个槽）</source>
            <translation>No slot %1 (this calibration has %2 slots)</translation>
        </message>
        <message>
            <source>标定参数</source>
            <translation>Calibration parameters</translation>
        </message>
        <message>
            <source>平台步长</source>
            <translation>Stage step</translation>
        </message>
        <message>
            <source>Δx %1 mm、Δy %2 mm、Δθ %3°</source>
            <translation>Δx %1 mm, Δy %2 mm, Δθ %3°</translation>
        </message>
        <message>
            <source>旋转中心求精</source>
            <translation>Rotation center refinement</translation>
        </message>
        <message>
            <source>求精角 %1°，%2 次</source>
            <translation>Refine angle %1°, %2 time(s)</translation>
        </message>
        <message>
            <source>图像尺寸</source>
            <translation>Image size</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
        <message>
            <source>标定结果</source>
            <translation>Calibration result</translation>
        </message>
        <message>
            <source>状态</source>
            <translation>Status</translation>
        </message>
        <message>
            <source>未标定</source>
            <translation>Not calibrated</translation>
        </message>
        <message>
            <source>已标定</source>
            <translation>Calibrated</translation>
        </message>
        <message>
            <source>H 第 1 行（h0 h1 h2）</source>
            <translation>H row 1 (h0 h1 h2)</translation>
        </message>
        <message>
            <source>H 第 2 行（h3 h4 h5）</source>
            <translation>H row 2 (h3 h4 h5)</translation>
        </message>
        <message>
            <source>H 第 3 行（h6 h7 h8）</source>
            <translation>H row 3 (h6 h7 h8)</translation>
        </message>
        <message>
            <source>旋转中心 B（基准 Mark 相对旋转中心）</source>
            <translation>Rotation center B (reference mark relative to rotation center)</translation>
        </message>
        <message>
            <source>基准像点 m</source>
            <translation>Reference image point m</translation>
        </message>
        <message>
            <source>标定轴位 Q</source>
            <translation>Calibration axis position Q</translation>
        </message>
        <message>
            <source>φ 图像 → 平台夹角</source>
            <translation>φ image → stage angle</translation>
        </message>
        <message>
            <source>求精增量 g</source>
            <translation>Refine increment g</translation>
        </message>
        <message>
            <source>评价（标定时存下）</source>
            <translation>Evaluation (saved at calibration)</translation>
        </message>
        <message>
            <source>评价（按存档像点现算）</source>
            <translation>Evaluation (computed from archived image points)</translation>
        </message>
        <message>
            <source>评价结论</source>
            <translation>Evaluation result</translation>
        </message>
        <message>
            <source>全部通过</source>
            <translation>All passed</translation>
        </message>
        <message>
            <source>有不通过的项（只提示，不拦 PLC）</source>
            <translation>Some items failed (hint only, PLC is not blocked)</translation>
        </message>
        <message>
            <source>算不出（存档像点不全）</source>
            <translation>Not computable (archived image points incomplete)</translation>
        </message>
        <message>
            <source>诊断</source>
            <translation>Diagnosis</translation>
        </message>
        <message>
            <source>算不出</source>
            <translation>Not computable</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignFieldSpec</name>
        <message>
            <source>路径上的「%1」不是对象</source>
            <translation>"%1" on the path is not an object</translation>
        </message>
        <message>
            <source>路径上的第 %1 项不是数组</source>
            <translation>Item %1 on the path is not an array</translation>
        </message>
        <message>
            <source>下标 %1 越界（数组长 %2）</source>
            <translation>Index %1 out of range (array length %2)</translation>
        </message>
        <message>
            <source>+1（与平台坐标同向）</source>
            <translation>+1 (same as stage coordinate)</translation>
        </message>
        <message>
            <source>−1（与平台坐标反向）</source>
            <translation>−1 (opposite to stage coordinate)</translation>
        </message>
        <message>
            <source>直接驱动（读数即角度）</source>
            <translation>Direct drive (reading is the angle)</translation>
        </message>
        <message>
            <source>直线驱动（读数是推杆行程 mm）</source>
            <translation>Linear drive (reading is the pusher stroke in mm)</translation>
        </message>
        <message>
            <source>固定型（tan）</source>
            <translation>Fixed (tan)</translation>
        </message>
        <message>
            <source>滑动型（sin）</source>
            <translation>Sliding (sin)</translation>
        </message>
        <message>
            <source>平台类型</source>
            <translation>Stage type</translation>
        </message>
        <message>
            <source>X 轴方向</source>
            <translation>X axis direction</translation>
        </message>
        <message>
            <source>XCType：PLC 轴正向与平台坐标正向相同取 +1，相反取 −1</source>
            <translation>XCType: +1 if the PLC axis positive direction equals the stage coordinate, −1 if opposite</translation>
        </message>
        <message>
            <source>Y 轴方向</source>
            <translation>Y axis direction</translation>
        </message>
        <message>
            <source>YCType：平台坐标 Y 向下；缺省 −1</source>
            <translation>YCType: stage Y points down; default −1</translation>
        </message>
        <message>
            <source>D 轴方向</source>
            <translation>D axis direction</translation>
        </message>
        <message>
            <source>DCType：平台坐标 D 顺时针为正；缺省 −1</source>
            <translation>DCType: stage D is positive clockwise; default −1</translation>
        </message>
        <message>
            <source>D 驱动</source>
            <translation>D drive</translation>
        </message>
        <message>
            <source>DDType</source>
            <translation>DDType</translation>
        </message>
        <message>
            <source>直线驱动形式</source>
            <translation>Linear drive type</translation>
        </message>
        <message>
            <source>DDLineType：只在直线驱动时起作用</source>
            <translation>DDLineType: only used with linear drive</translation>
        </message>
        <message>
            <source>直线驱动臂长</source>
            <translation>Linear drive arm length</translation>
        </message>
        <message>
            <source>RLength：直线驱动换算角度用；缺省 100</source>
            <translation>RLength: used to convert linear stroke to angle; default 100</translation>
        </message>
        <message>
            <source>相机安装</source>
            <translation>Camera mounting</translation>
        </message>
        <message>
            <source>独立固定</source>
            <translation>Fixed, independent</translation>
        </message>
        <message>
            <source>独立 X 轴</source>
            <translation>Independent X axis</translation>
        </message>
        <message>
            <source>独立 XY 轴</source>
            <translation>Independent XY axes</translation>
        </message>
        <message>
            <source>共享平台 X 轴</source>
            <translation>On the stage X axis</translation>
        </message>
        <message>
            <source>系统（全部对位工位共用）</source>
            <translation>System (shared by all alignment stations)</translation>
        </message>
        <message>
            <source>XY 整数化指数</source>
            <translation>XY integer exponent</translation>
        </message>
        <message>
            <source>CommXYUnitExp：发 PLC 的整数 = 值 × 10^指数（工位没开「用工位自己的指数」时用它）</source>
            <translation>CommXYUnitExp: integer sent to the PLC = value × 10^exponent (used when the station does not use its own exponents)</translation>
        </message>
        <message>
            <source>D 整数化指数</source>
            <translation>D integer exponent</translation>
        </message>
        <message>
            <source>CommDUnitExp：角度的整数化指数</source>
            <translation>CommDUnitExp: integer exponent for angles</translation>
        </message>
        <message>
            <source>发送延时</source>
            <translation>Send delay</translation>
        </message>
        <message>
            <source>品种数（大品种数）</source>
            <translation>Product count (main products)</translation>
        </message>
        <message>
            <source>nMaxFAJobNums。品种只补不删：调大会在下次装配时补缺省品种，调小不删</source>
            <translation>nMaxFAJobNums. Products are only added, never removed: increasing it adds default products at the next assembly; decreasing removes nothing</translation>
        </message>
        <message>
            <source>每个大品种的小品种数</source>
            <translation>Sub-products per main product</translation>
        </message>
        <message>
            <source>MaxChildJobNums：只在工位开了「大小品种」时生效</source>
            <translation>MaxChildJobNums: only effective when the station enables main/sub products</translation>
        </message>
        <message>
            <source>只用检查模式</source>
            <translation>Check mode only</translation>
        </message>
        <message>
            <source>CheckModeOnly：装载品种时强制检查模式（BV 读写都强制为真）</source>
            <translation>CheckModeOnly: forces check mode when loading a product (BV forces it to true on read and write)</translation>
        </message>
        <message>
            <source>精度与补偿按 μm 显示</source>
            <translation>Show precision and offsets in μm</translation>
        </message>
        <message>
            <source>Change2um：品种页的精度、基础补偿、补偿 1..25 的 X / Y 以 μm 显示（2 位小数），θ 仍为度；存储始终是 mm，补偿上限按 mm 判（修正 BV 拿 μm 比 mm 的缺陷）</source>
            <translation>Change2um: precision, base offset and offsets 1..25 X / Y on the Products page are shown in μm (2 decimals), θ stays in degrees; storage is always mm and the offset limit is checked in mm (fixes BV comparing μm against mm)</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>工位标识</source>
            <translation>Station ID</translation>
        </message>
        <message>
            <source>也是运行数据目录名 recipes/align/&lt;工位&gt;/，改名会让数据对不上，这里不让改</source>
            <translation>Also the runtime data folder name recipes/align/&lt;station&gt;/; renaming would mismatch the data, so it cannot be changed here</translation>
        </message>
        <message>
            <source>BV 序号</source>
            <translation>BV index</translation>
        </message>
        <message>
            <source>BV 的 WS&lt;g&gt;（导入时定下）</source>
            <translation>BV WS&lt;g&gt; (fixed at import)</translation>
        </message>
        <message>
            <source>显示名</source>
            <translation>Display name</translation>
        </message>
        <message>
            <source>BV 的 PlatformCustomName，如「预对位」</source>
            <translation>BV PlatformCustomName, e.g. "Pre-alignment"</translation>
        </message>
        <message>
            <source>平台</source>
            <translation>Stage</translation>
        </message>
        <message>
            <source>中间平台（通信换算用）</source>
            <translation>Intermediate stage (for communication conversion)</translation>
        </message>
        <message>
            <source>位置与相机</source>
            <translation>Positions and cameras</translation>
        </message>
        <message>
            <source>位置数</source>
            <translation>Position count</translation>
        </message>
        <message>
            <source>PosNum。不分离 ≤ 8；分离时只能是 4、6…16。P1 只做每侧 1 或 2 个点。调小会删掉多出的位置映射</source>
            <translation>PosNum. Not separated: ≤ 8; separated: only 4, 6…16. P1 only supports 1 or 2 points per side. Decreasing it removes extra position mappings</translation>
        </message>
        <message>
            <source>相机数</source>
            <translation>Camera count</translation>
        </message>
        <message>
            <source>CamNum：不能多于位置数；分离时至少 2</source>
            <translation>CamNum: not more than the position count; at least 2 when separated</translation>
        </message>
        <message>
            <source>目标 / 对象分离</source>
            <translation>Target / object separated</translation>
        </message>
        <message>
            <source>TargetObjectCamSeparate：分离时位置 [0, N/2) 是对象、[N/2, N) 是目标</source>
            <translation>TargetObjectCamSeparate: when separated, positions [0, N/2) are objects and [N/2, N) are targets</translation>
        </message>
        <message>
            <source>目标随平台移动</source>
            <translation>Target moves with stage</translation>
        </message>
        <message>
            <source>不随平台</source>
            <translation>Does not move with stage</translation>
        </message>
        <message>
            <source>随平台</source>
            <translation>Moves with stage</translation>
        </message>
        <message>
            <source>AlignerTargetMoveType：决定目标轴修正用哪个对象轴位</source>
            <translation>AlignerTargetMoveType: decides which object axis position the target axis correction uses</translation>
        </message>
        <message>
            <source>共享相机系统</source>
            <translation>Shared camera system</translation>
        </message>
        <message>
            <source>ShareCamSystem</source>
            <translation>ShareCamSystem</translation>
        </message>
        <message>
            <source>大小品种</source>
            <translation>Main/sub products</translation>
        </message>
        <message>
            <source>EnableProductFaChd：品种数 = 大品种数 × 小品种数</source>
            <translation>EnableProductFaChd: product count = main products × sub products</translation>
        </message>
        <message>
            <source>多标定扩展数</source>
            <translation>Multi-calibration extensions</translation>
        </message>
        <message>
            <source>PLC 通信</source>
            <translation>PLC communication</translation>
        </message>
        <message>
            <source>PLC 通道</source>
            <translation>PLC channel</translation>
        </message>
        <message>
            <source>方案 comm 段里的通道名（传输与帧在那里配；同一台 PLC 不配两份）</source>
            <translation>Channel name in the recipe comm section (transport and framing are configured there; do not configure the same PLC twice)</translation>
        </message>
        <message>
            <source>协议号</source>
            <translation>Protocol number</translation>
        </message>
        <message>
            <source>65 基恩士上位链路（网口）</source>
            <translation>65 Keyence host link (Ethernet)</translation>
        </message>
        <message>
            <source>62 基恩士上位链路（串口）</source>
            <translation>62 Keyence host link (serial)</translation>
        </message>
        <message>
            <source>34 三菱 MC 3E 二进制（网口）</source>
            <translation>34 Mitsubishi MC 3E binary (Ethernet)</translation>
        </message>
        <message>
            <source>36 三菱 MC 3E 二进制（UDP）</source>
            <translation>36 Mitsubishi MC 3E binary (UDP)</translation>
        </message>
        <message>
            <source>64 基恩士走 MC 3E</source>
            <translation>64 Keyence via MC 3E</translation>
        </message>
        <message>
            <source>PlatformType。Quartz 现只支持 0 = XYD，其余类型引擎拒绝装配</source>
            <translation>PlatformType. Quartz currently supports only 0 = XYD; other types are rejected at assembly</translation>
        </message>
        <message>
            <source>CamPlatformType。Quartz 现只支持独立固定</source>
            <translation>CamPlatformType. Quartz currently supports only independent fixed</translation>
        </message>
        <message>
            <source>CommDelay。暂不执行发送延时（导入报告里列为不支持）</source>
            <translation>CommDelay. Send delay is not executed yet (listed as unsupported in the import report)</translation>
        </message>
        <message>
            <source>0 = 不启用；1..3 = 每个位置另有几组多标定扩展槽（P2 起执行）</source>
            <translation>0 = disabled; 1..3 = number of extra multi-calibration extension slots per position (executed since P2)</translation>
        </message>
        <message>
            <source>BV ProtocolType（记录来源）。Quartz 现只支持这五种</source>
            <translation>BV ProtocolType (source record). Quartz currently supports only these five</translation>
        </message>
        <message>
            <source>寄存器形态</source>
            <translation>Register form</translation>
        </message>
        <message>
            <source>双字</source>
            <translation>double word</translation>
        </message>
        <message>
            <source>单字</source>
            <translation>single word</translation>
        </message>
        <message>
            <source>RegiterType（原拼写）</source>
            <translation>RegiterType (original spelling)</translation>
        </message>
        <message>
            <source>合帧（读写轴位随指令）</source>
            <translation>Combined frame (axis positions with the command)</translation>
        </message>
        <message>
            <source>ReadWriteAxisPosWithCmd：关 = 分体</source>
            <translation>ReadWriteAxisPosWithCmd: off = split</translation>
        </message>
        <message>
            <source>参数槽 YXD 顺序</source>
            <translation>Parameter slots in YXD order</translation>
        </message>
        <message>
            <source>CmdParamOrderType = 1</source>
            <translation>CmdParamOrderType = 1</translation>
        </message>
        <message>
            <source>基址 B</source>
            <translation>Base address B</translation>
        </message>
        <message>
            <source>RegAddress：本工位寄存器块的起始字地址（块长 88 字）</source>
            <translation>RegAddress: start word address of this station's register block (88 words long)</translation>
        </message>
        <message>
            <source>临时区 T</source>
            <translation>Temporary area T</translation>
        </message>
        <message>
            <source>TempRegAddress：绝对地址（不加 B）</source>
            <translation>TempRegAddress: absolute address (B not added)</translation>
        </message>
        <message>
            <source>用工位自己的整数化指数</source>
            <translation>Use the station's own integer exponents</translation>
        </message>
        <message>
            <source>UsePlatformComm：开 = 用下面三个工位指数；关 = 用系统的 XY / D 指数</source>
            <translation>UsePlatformComm: on = use the three station exponents below; off = use the system XY / D exponents</translation>
        </message>
        <message>
            <source>工位 X 指数</source>
            <translation>Station X exponent</translation>
        </message>
        <message>
            <source>CommXUnitExp（缺省 4）</source>
            <translation>CommXUnitExp (default 4)</translation>
        </message>
        <message>
            <source>工位 Y 指数</source>
            <translation>Station Y exponent</translation>
        </message>
        <message>
            <source>CommYUnitExp（缺省 4）</source>
            <translation>CommYUnitExp (default 4)</translation>
        </message>
        <message>
            <source>工位 D 指数</source>
            <translation>Station D exponent</translation>
        </message>
        <message>
            <source>CommDUnitExp（缺省 5）</source>
            <translation>CommDUnitExp (default 5)</translation>
        </message>
        <message>
            <source>精度未达回码</source>
            <translation>Precision-not-met reply code</translation>
        </message>
        <message>
            <source>RePlcSymbol：对位精度未达时回给 PLC 的码（缺键 2）</source>
            <translation>RePlcSymbol: code returned to the PLC when the alignment precision is not met (missing key: 2)</translation>
        </message>
        <message>
            <source>FTOC 成功回码</source>
            <translation>FTOC success reply code</translation>
        </message>
        <message>
            <source>RePlcSymbolFTOC（缺键 0）</source>
            <translation>RePlcSymbolFTOC (missing key: 0)</translation>
        </message>
        <message>
            <source>写视觉在线状态</source>
            <translation>Write vision online status</translation>
        </message>
        <message>
            <source>VisionOnLineStatus：运行 1 / 停止 2 / 退出 3 写到 B+48</source>
            <translation>VisionOnLineStatus: writes run 1 / stop 2 / exit 3 to B+48</translation>
        </message>
        <message>
            <source>FCHK 特殊握手</source>
            <translation>FCHK special handshake</translation>
        </message>
        <message>
            <source>UseSpecialComm</source>
            <translation>UseSpecialComm</translation>
        </message>
        <message>
            <source>单次读上限</source>
            <translation>Max words per read</translation>
        </message>
        <message>
            <source>字</source>
            <translation>words</translation>
        </message>
        <message>
            <source>MaxReadRegAddrNum（缺省 200）</source>
            <translation>MaxReadRegAddrNum (default 200)</translation>
        </message>
        <message>
            <source>单次写上限</source>
            <translation>Max words per write</translation>
        </message>
        <message>
            <source>MaxWriteRegAddrNum（缺省 200；长块分包）</source>
            <translation>MaxWriteRegAddrNum (default 200; long blocks are split)</translation>
        </message>
        <message>
            <source>兼容 / 修正开关（缺省照抄 BV）</source>
            <translation>Compatibility / fix switches (default: same as BV)</translation>
        </message>
        <message>
            <source>X-28 修正：FOBJ 拍完即对位块</source>
            <translation>X-28 fix: FOBJ align-after-search block</translation>
        </message>
        <message>
            <source>开 = 按意图修正；关 = 照抄 BV</source>
            <translation>On = fixed as intended; off = same as BV</translation>
        </message>
        <message>
            <source>X-39 兼容：单字 FGTC 收双字码</source>
            <translation>X-39 compatibility: single-word FGTC accepts double-word code</translation>
        </message>
        <message>
            <source>关 = 单字 FGTC 收 69（照抄 BV）</source>
            <translation>Off = single-word FGTC accepts 69 (same as BV)</translation>
        </message>
        <message>
            <source>E1 开链路扩到所有读</source>
            <translation>E1 open link on every read</translation>
        </message>
        <message>
            <source>关 = 照 BV 只在轮询读指令块时开链路</source>
            <translation>Off = like BV, open link only when polling the command block</translation>
        </message>
        <message>
            <source>X-55 修正：不回复改回失败</source>
            <translation>X-55 fix: reply failure instead of silence</translation>
        </message>
        <message>
            <source>开 = 设计内的不回复改为回失败（PLC 会收到 BV 从不发的失败码）</source>
            <translation>On = by-design silences reply failure instead (the PLC receives failure codes BV never sends)</translation>
        </message>
        <message>
            <source>平台选项</source>
            <translation>Stage options</translation>
        </message>
        <message>
            <source>补偿上限 X</source>
            <translation>Offset limit X</translation>
        </message>
        <message>
            <source>OffsetMaxX：品种补偿与 FOFS 的上限（|值| 超过即拒）</source>
            <translation>OffsetMaxX: limit for product offsets and FOFS (rejected if |value| exceeds it)</translation>
        </message>
        <message>
            <source>补偿上限 Y</source>
            <translation>Offset limit Y</translation>
        </message>
        <message>
            <source>OffsetMaxY（BV 允许负数，负数让一切补偿都被拒）</source>
            <translation>OffsetMaxY (BV allows negatives; a negative value rejects every offset)</translation>
        </message>
        <message>
            <source>补偿上限 θ</source>
            <translation>Offset limit θ</translation>
        </message>
        <message>
            <source>OffsetMaxD</source>
            <translation>OffsetMaxD</translation>
        </message>
        <message>
            <source>防撞上限 X</source>
            <translation>Collision upper limit X</translation>
        </message>
        <message>
            <source>AxisMoveMaxX：超限回 7002、不发 MMVA；上限必须大于下限</source>
            <translation>AxisMoveMaxX: exceeding returns 7002 and sends no MMVA; the upper limit must be greater than the lower limit</translation>
        </message>
        <message>
            <source>防撞下限 X</source>
            <translation>Collision lower limit X</translation>
        </message>
        <message>
            <source>防撞上限 Y</source>
            <translation>Collision upper limit Y</translation>
        </message>
        <message>
            <source>防撞下限 Y</source>
            <translation>Collision lower limit Y</translation>
        </message>
        <message>
            <source>防撞上限 θ</source>
            <translation>Collision upper limit θ</translation>
        </message>
        <message>
            <source>防撞下限 θ</source>
            <translation>Collision lower limit θ</translation>
        </message>
        <message>
            <source>防撞判定方式</source>
            <translation>Collision judgment</translation>
        </message>
        <message>
            <source>上下限</source>
            <translation>Limits</translation>
        </message>
        <message>
            <source>MoveLimitJudgeMode（UVWR 管控永不超限，照抄 BV）</source>
            <translation>MoveLimitJudgeMode (UVWR never exceeds the limit, same as BV)</translation>
        </message>
        <message>
            <source>一次对位</source>
            <translation>Align once</translation>
        </message>
        <message>
            <source>拍完即对位</source>
            <translation>Align right after search</translation>
        </message>
        <message>
            <source>FACO 一次对位精度判定</source>
            <translation>FACO one-shot precision check</translation>
        </message>
        <message>
            <source>标定结果自动复制</source>
            <translation>Auto-copy calibration results</translation>
        </message>
        <message>
            <source>标定走位发相对量</source>
            <translation>Send relative calibration moves</translation>
        </message>
        <message>
            <source>标定走位 X 取反</source>
            <translation>Invert calibration move X</translation>
        </message>
        <message>
            <source>只翻走位，不翻拟合与运行输出（K-08）</source>
            <translation>Only inverts the moves, not the fit or runtime outputs (K-08)</translation>
        </message>
        <message>
            <source>标定走位 Y 取反</source>
            <translation>Invert calibration move Y</translation>
        </message>
        <message>
            <source>标定走位 θ 取反</source>
            <translation>Invert calibration move θ</translation>
        </message>
        <message>
            <source>目标自标定对位模式</source>
            <translation>Target auto-calibration align mode</translation>
        </message>
        <message>
            <source>缺省（靠关联）</source>
            <translation>Default (by association)</translation>
        </message>
        <message>
            <source>对象端对准后移到目标端</source>
            <translation>Align at object side, then move to target side</translation>
        </message>
        <message>
            <source>目标端（同 1）</source>
            <translation>Target side (same as 1)</translation>
        </message>
        <message>
            <source>每次移动前先读轴位</source>
            <translation>Read axis position before every move</translation>
        </message>
        <message>
            <source>目标拍照平台位置一致</source>
            <translation>Same stage position for target shots</translation>
        </message>
        <message>
            <source>对象拍照平台位置一致</source>
            <translation>Same stage position for object shots</translation>
        </message>
        <message>
            <source>按模板切换曝光</source>
            <translation>Switch exposure per template</translation>
        </message>
        <message>
            <source>定位失败重拍</source>
            <translation>Retake on locate failure</translation>
        </message>
        <message>
            <source>重拍次数</source>
            <translation>Retake count</translation>
        </message>
        <message>
            <source>SearchTimes：1..10</source>
            <translation>SearchTimes: 1..10</translation>
        </message>
        <message>
            <source>落盘 SearchData</source>
            <translation>Save SearchData</translation>
        </message>
        <message>
            <source>启用候补定位</source>
            <translation>Enable candidate search</translation>
        </message>
        <message>
            <source>对象检查只在对位过程执行</source>
            <translation>Object check only during alignment</translation>
        </message>
        <message>
            <source>目标检查只在对位过程执行</source>
            <translation>Target check only during alignment</translation>
        </message>
        <message>
            <source>对位后保留目标结果</source>
            <translation>Keep target result after alignment</translation>
        </message>
        <message>
            <source>对位后保留对象结果</source>
            <translation>Keep object result after alignment</translation>
        </message>
        <message>
            <source>目标定位失败手动选点</source>
            <translation>Manual pick on target search failure</translation>
        </message>
        <message>
            <source>ManualAfTarSearchFail：目标重拍之后仍找不到时，运行画面在该位置的图上提示人点 Mark（不弹窗）</source>
            <translation>ManualAfTarSearchFail: when the target still cannot be found after retries, the run screen prompts to click the Mark on that position's image (no dialog)</translation>
        </message>
        <message>
            <source>对象定位失败手动选点</source>
            <translation>Manual pick on object search failure</translation>
        </message>
        <message>
            <source>手动选点通知 PLC</source>
            <translation>Notify PLC during manual pick</translation>
        </message>
        <message>
            <source>SetVisionManualSearchToPLC：等人点之前写 B+56 = 1（单字 B+23），结束写 0</source>
            <translation>SetVisionManualSearchToPLC: write B+56 = 1 (single-word B+23) before waiting for the click, write 0 when done</translation>
        </message>
        <message>
            <source>手动选点等多久</source>
            <translation>Manual pick timeout</translation>
        </message>
        <message>
            <source>Quartz 加的上限（QU-10；BV 没有超时、不点就一直挂着）：到点按「没选」失败回复 PLC。缺省 60000 ms</source>
            <translation>Limit added by Quartz (QU-10; BV has no timeout and hangs until clicked): when it expires the command fails as "not picked" and replies to the PLC. Default 60000 ms</translation>
        </message>
        <message>
            <source>FVAS / FVPC 改了立刻生效（修正）</source>
            <translation>FVAS / FVPC take effect immediately (fix)</translation>
        </message>
        <message>
            <source>D-149 修正开关（BV 没有）：PLC 的 FVAS 改的虚拟对象使能、FVPC 读入的产品尺寸，下一条指令就进对位计算。不勾 = 照 BV：要到切品种 / 重启 / 界面改品种参数才生效</source>
            <translation>D-149 fix switch (not in BV): the virtual object enable changed by PLC FVAS and the product size read by FVPC enter the alignment from the next command. Unchecked = as BV: they take effect only after a product switch / restart / editing product parameters in the UI</translation>
        </message>
        <message>
            <source>品种</source>
            <translation>Product</translation>
        </message>
        <message>
            <source>品种名</source>
            <translation>Product name</translation>
        </message>
        <message>
            <source>BV 新建品种叫 ------</source>
            <translation>BV names new products ------</translation>
        </message>
        <message>
            <source>精度与次数</source>
            <translation>Precision and count</translation>
        </message>
        <message>
            <source>精度 X</source>
            <translation>Precision X</translation>
        </message>
        <message>
            <source>AlignPrecisionX：|偏差| ≤ 精度算到位（含等号）；只收非负</source>
            <translation>AlignPrecisionX: in place when |deviation| ≤ precision (inclusive); non-negative only</translation>
        </message>
        <message>
            <source>精度 Y</source>
            <translation>Precision Y</translation>
        </message>
        <message>
            <source>精度 θ</source>
            <translation>Precision θ</translation>
        </message>
        <message>
            <source>最多对位次数</source>
            <translation>Max alignment count</translation>
        </message>
        <message>
            <source>AlignMaxTime：界面只收 1..50。显示 0 的是导入的 BV 数据（只对一次、不验精度，照抄 X-49）</source>
            <translation>AlignMaxTime: the UI accepts 1..50 only. 0 comes from imported BV data (align once without checking precision, same as X-49)</translation>
        </message>
        <message>
            <source>一次对位精度口径</source>
            <translation>One-shot precision basis</translation>
        </message>
        <message>
            <source>比产品偏差</source>
            <translation>Compare product deviation</translation>
        </message>
        <message>
            <source>比平台偏差</source>
            <translation>Compare stage deviation</translation>
        </message>
        <message>
            <source>拍照延时</source>
            <translation>Shot delays</translation>
        </message>
        <message>
            <source>目标拍照前延时</source>
            <translation>Delay before target shot</translation>
        </message>
        <message>
            <source>对象拍照前延时</source>
            <translation>Delay before object shot</translation>
        </message>
        <message>
            <source>对象第二次延时</source>
            <translation>Second object delay</translation>
        </message>
        <message>
            <source>求解方式</source>
            <translation>Solve method</translation>
        </message>
        <message>
            <source>2v2 对位方式</source>
            <translation>2v2 alignment mode</translation>
        </message>
        <message>
            <source>定位点中心对位</source>
            <translation>Main point center</translation>
        </message>
        <message>
            <source>定位点基准 1</source>
            <translation>Main point reference 1</translation>
        </message>
        <message>
            <source>定位点基准 2</source>
            <translation>Main point reference 2</translation>
        </message>
        <message>
            <source>定位点 1 + 辅助点边 2</source>
            <translation>Main point 1 + auxiliary edge 2</translation>
        </message>
        <message>
            <source>辅助点边 1 + 定位点 2</source>
            <translation>Auxiliary edge 1 + main point 2</translation>
        </message>
        <message>
            <source>辅助点边对边（基准边 1）</source>
            <translation>Auxiliary edge to edge (reference edge 1)</translation>
        </message>
        <message>
            <source>辅助点边对边（基准边 2）</source>
            <translation>Auxiliary edge to edge (reference edge 2)</translation>
        </message>
        <message>
            <source>辅助点中心对位</source>
            <translation>Auxiliary point center</translation>
        </message>
        <message>
            <source>辅助点垂直中心对位</source>
            <translation>Auxiliary point perpendicular center</translation>
        </message>
        <message>
            <source>移动类型</source>
            <translation>Move type</translation>
        </message>
        <message>
            <source>AlignerMoveType：求解只特判 XY（K-06）</source>
            <translation>AlignerMoveType: the solver only special-cases XY (K-06)</translation>
        </message>
        <message>
            <source>权重</source>
            <translation>Weight</translation>
        </message>
        <message>
            <source>AlignerWeight：0..1，只在带权重的方式里用</source>
            <translation>AlignerWeight: 0..1, only used by weighted modes</translation>
        </message>
        <message>
            <source>角度垂直</source>
            <translation>Angle perpendicular</translation>
        </message>
        <message>
            <source>垂直模式</source>
            <translation>Perpendicular mode</translation>
        </message>
        <message>
            <source>不变</source>
            <translation>no change</translation>
        </message>
        <message>
            <source>刚体最小二乘</source>
            <translation>Rigid least squares</translation>
        </message>
        <message>
            <source>最小距离</source>
            <translation>Minimum distance</translation>
        </message>
        <message>
            <source>平均距离</source>
            <translation>Average distance</translation>
        </message>
        <message>
            <source>补偿方式</source>
            <translation>Offset method</translation>
        </message>
        <message>
            <source>补偿坐标系</source>
            <translation>Offset coordinate system</translation>
        </message>
        <message>
            <source>Mark 坐标系</source>
            <translation>Mark coordinates</translation>
        </message>
        <message>
            <source>平台坐标系</source>
            <translation>Stage coordinates</translation>
        </message>
        <message>
            <source>混合（角度按 Mark、XY 按平台）</source>
            <translation>Mixed (angle by Mark, XY by stage)</translation>
        </message>
        <message>
            <source>对角 Mark 坐标系（P2）</source>
            <translation>Diagonal Mark coordinates (P2)</translation>
        </message>
        <message>
            <source>对角 Mark 坐标系 2（P2）</source>
            <translation>Diagonal Mark coordinates 2 (P2)</translation>
        </message>
        <message>
            <source>补偿 X 取反</source>
            <translation>Invert offset X</translation>
        </message>
        <message>
            <source>补偿 Y 取反</source>
            <translation>Invert offset Y</translation>
        </message>
        <message>
            <source>补偿 θ 取反</source>
            <translation>Invert offset θ</translation>
        </message>
        <message>
            <source>补偿 X / Y 对调</source>
            <translation>Swap offset X / Y</translation>
        </message>
        <message>
            <source>先逐轴取反、后对调</source>
            <translation>Invert per axis first, then swap</translation>
        </message>
        <message>
            <source>输出 X 反向</source>
            <translation>Reverse output X</translation>
        </message>
        <message>
            <source>AlnOffsetReverseX：只作用于运动量 O 与绝对位 A</source>
            <translation>AlnOffsetReverseX: only affects motion O and absolute position A</translation>
        </message>
        <message>
            <source>输出 Y 反向</source>
            <translation>Reverse output Y</translation>
        </message>
        <message>
            <source>输出 θ 反向</source>
            <translation>Reverse output θ</translation>
        </message>
        <message>
            <source>目标补偿</source>
            <translation>Target offset</translation>
        </message>
        <message>
            <source>使用目标补偿多次对位</source>
            <translation>Use target offset for repeated alignment</translation>
        </message>
        <message>
            <source>目标补偿 X</source>
            <translation>Target offset X</translation>
        </message>
        <message>
            <source>目标补偿 Y</source>
            <translation>Target offset Y</translation>
        </message>
        <message>
            <source>补偿后的绝对位作备用轴位发 PLC</source>
            <translation>Send the offset absolute position to the PLC as a spare axis position</translation>
        </message>
        <message>
            <source>目标固定补偿</source>
            <translation>Target fixed offset</translation>
        </message>
        <message>
            <source>EnableAlnTargetFixOffset（分离平台，P2 求取）</source>
            <translation>EnableAlnTargetFixOffset (separated stages, obtained in P2)</translation>
        </message>
        <message>
            <source>固定补偿依据</source>
            <translation>Fixed offset basis</translation>
        </message>
        <message>
            <source>按产品</source>
            <translation>By product</translation>
        </message>
        <message>
            <source>按二维码</source>
            <translation>By 2D code</translation>
        </message>
        <message>
            <source>候补模板</source>
            <translation>Candidate templates</translation>
        </message>
        <message>
            <source>目标候补搜索</source>
            <translation>Target candidate search</translation>
        </message>
        <message>
            <source>目标成对搜索</source>
            <translation>Target paired search</translation>
        </message>
        <message>
            <source>TargetCandidateSync：所有位置同用一个候补号</source>
            <translation>TargetCandidateSync: all positions use the same candidate number</translation>
        </message>
        <message>
            <source>目标候补 1 有效</source>
            <translation>Target candidate 1 valid</translation>
        </message>
        <message>
            <source>目标候补 2 有效</source>
            <translation>Target candidate 2 valid</translation>
        </message>
        <message>
            <source>目标候补 3 有效</source>
            <translation>Target candidate 3 valid</translation>
        </message>
        <message>
            <source>目标候补 4 有效</source>
            <translation>Target candidate 4 valid</translation>
        </message>
        <message>
            <source>对象候补搜索</source>
            <translation>Object candidate search</translation>
        </message>
        <message>
            <source>对象成对搜索</source>
            <translation>Object paired search</translation>
        </message>
        <message>
            <source>对象候补 1 有效</source>
            <translation>Object candidate 1 valid</translation>
        </message>
        <message>
            <source>对象候补 2 有效</source>
            <translation>Object candidate 2 valid</translation>
        </message>
        <message>
            <source>对象候补 3 有效</source>
            <translation>Object candidate 3 valid</translation>
        </message>
        <message>
            <source>对象候补 4 有效</source>
            <translation>Object candidate 4 valid</translation>
        </message>
        <message>
            <source>Quartz 工位</source>
            <translation>Quartz station</translation>
        </message>
        <message>
            <source>相机号</source>
            <translation>Camera no.</translation>
        </message>
        <message>
            <source>使能</source>
            <translation>Enabled</translation>
        </message>
        <message>
            <source>目标 Mark 节点</source>
            <translation>Target mark node</translation>
        </message>
        <message>
            <source>目标候补数</source>
            <translation>Target candidates</translation>
        </message>
        <message>
            <source>对象 Mark 节点</source>
            <translation>Object mark node</translation>
        </message>
        <message>
            <source>对象候补数</source>
            <translation>Object candidates</translation>
        </message>
        <message>
            <source>标定 Mark 节点</source>
            <translation>Calibration mark node</translation>
        </message>
        <message>
            <source>标定候补数</source>
            <translation>Calibration candidates</translation>
        </message>
        <message>
            <source>没有要改的对象</source>
            <translation>Nothing to edit</translation>
        </message>
        <message>
            <source>路径「%1」写错了</source>
            <translation>Path "%1" is malformed</translation>
        </message>
        <message>
            <source>写不进「%1」：%2</source>
            <translation>Cannot write "%1": %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignManualPick</name>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>目标</source>
            <translation>target</translation>
        </message>
        <message>
            <source>手动选点 · %1 位置 %2 %3</source>
            <translation>Manual pick · %1 position %2 %3</translation>
        </message>
        <message>
            <source>（品种 %1）</source>
            <translation> (product %1)</translation>
        </message>
        <message>
            <source>剩 %1 s</source>
            <translation>%1 s left</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignPageModel</name>
        <message>
            <source>方案的 align 段解析失败，结构配置只读（先修方案文件或重新导入）：%1</source>
            <translation>The recipe's align section failed to parse; structure is read-only (fix the recipe file or import again): %1</translation>
        </message>
        <message>
            <source>没有方案：对位配置只读</source>
            <translation>No recipe: alignment configuration is read-only</translation>
        </message>
        <message>
            <source>告警：%1</source>
            <translation>Warnings: %1</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>没有方案，改不了对位配置</source>
            <translation>No recipe, the alignment configuration cannot be edited</translation>
        </message>
        <message>
            <source>方案的 align 段解析失败，先修好再改：%1</source>
            <translation>The recipe's align section failed to parse; fix it before editing: %1</translation>
        </message>
        <message>
            <source>需要「对位设置」权限</source>
            <translation>Requires the "Alignment Settings" permission</translation>
        </message>
        <message>
            <source>虚拟对象示教没接上（组合根还没接）</source>
            <translation>Virtual object teaching is not connected (the composition root did not wire it)</translation>
        </message>
        <message>
            <source>没有这个对位工位</source>
            <translation>No such alignment workstation</translation>
        </message>
        <message>
            <source>停手片刻就写进方案并重装…</source>
            <translation>Will be written to the recipe and reloaded after a short pause…</translation>
        </message>
        <message>
            <source>没有第 %1 个对位工位</source>
            <translation>No alignment station #%1</translation>
        </message>
        <message>
            <source>工位标识与 BV 序号不能改（改了运行数据目录就对不上）</source>
            <translation>Station ID and BV index cannot be changed (the runtime data folder would no longer match)</translation>
        </message>
        <message>
            <source>位置 %1 超出位置数 %2</source>
            <translation>Position %1 exceeds the position count %2</translation>
        </message>
        <message>
            <source>位置号不能改</source>
            <translation>The position number cannot be changed</translation>
        </message>
        <message>
            <source>最多 %1 个对位工位</source>
            <translation>At most %1 alignment stations</translation>
        </message>
        <message>
            <source>换了配方：没来得及写进方案的结构改动属于换型前的配方，已作废（新配方里没有写入）</source>
            <translation>Recipe switched: structure changes not yet written belonged to the previous recipe and were discarded (nothing written into the new recipe)</translation>
        </message>
        <message>
            <source>没写进方案（改动已退回）：%1</source>
            <translation>Not written to the recipe (changes reverted): %1</translation>
        </message>
        <message>
            <source>没有改动</source>
            <translation>No changes</translation>
        </message>
        <message>
            <source>；告警：%1</source>
            <translation>; warnings: %1</translation>
        </message>
        <message>
            <source>已写进方案；程序退出，不重装（下次启动按存下的方案装配）%1</source>
            <translation>Written to the solution; the program is exiting, no rebuild (the saved solution is assembled at next start)%1</translation>
        </message>
        <message>
            <source>已写进方案；没接重装：下次重装（重启、换型）时生效%1</source>
            <translation>Written to the recipe; no reload hooked up: takes effect at the next reload (restart, recipe switch)%1</translation>
        </message>
        <message>
            <source>已写进方案，重装失败：%1%2</source>
            <translation>Written to the recipe, reload failed: %1%2</translation>
        </message>
        <message>
            <source>已写进方案并重装生效%1</source>
            <translation>Written to the recipe and reloaded%1</translation>
        </message>
        <message>
            <source>没接对位运行数据（组合根还没接上）</source>
            <translation>Alignment runtime data not connected (composition root not wired yet)</translation>
        </message>
        <message>
            <source>没有选中对位工位</source>
            <translation>No alignment station selected</translation>
        </message>
        <message>
            <source>工位 %1 还没有运行数据（新加的工位要等写进方案并重装之后才有）</source>
            <translation>Station %1 has no runtime data yet (a newly added station gets it after it is written to the recipe and reloaded)</translation>
        </message>
        <message>
            <source>工位 %1 的运行数据没加载成功（文件坏了或导入中断），只读：先修好再改</source>
            <translation>Runtime data of station %1 failed to load (corrupt file or interrupted import), read-only: fix it first</translation>
        </message>
        <message>
            <source>没有品种 %1</source>
            <translation>No product %1</translation>
        </message>
        <message>
            <source>品种里没有「%1」这一项</source>
            <translation>The product has no item "%1"</translation>
        </message>
        <message>
            <source>补偿 %1 超出平台选项「补偿上限」%2，没写</source>
            <translation>Offset %1 exceeds the stage option "Offset limit" %2; not written</translation>
        </message>
        <message>
            <source>最多对位次数只收 1..50</source>
            <translation>Max alignment count accepts 1..50 only</translation>
        </message>
        <message>
            <source>品种名不能为空、不能超过 %1 字节</source>
            <translation>The product name must not be empty or longer than %1 bytes</translation>
        </message>
        <message>
            <source>品种号越界</source>
            <translation>Product index out of range</translation>
        </message>
        <message>
            <source>没写进品种表（改动已退回）：%1</source>
            <translation>Not written to the product table (changes reverted): %1</translation>
        </message>
        <message>
            <source>品种 %1 的 %2 已写入，引擎下一条指令就用新值</source>
            <translation>%2 of product %1 written; the engine uses the new value from the next command</translation>
        </message>
        <message>
            <source>对位引擎在跑：先停止再切品种</source>
            <translation>The alignment engine is running: stop it before switching products</translation>
        </message>
        <message>
            <source>没切成：%1</source>
            <translation>Not switched: %1</translation>
        </message>
        <message>
            <source>当前品种切到 %1（标定同号；下次启动对位时下发这个品种的曝光）</source>
            <translation>Current product switched to %1 (calibration uses the same number; its exposure is applied at the next alignment start)</translation>
        </message>
        <message>
            <source>导入失败（现有对位配置与数据都没动）：%1</source>
            <translation>Import failed (existing alignment configuration and data unchanged): %1</translation>
        </message>
        <message>
            <source>没有方案</source>
            <translation>No recipe</translation>
        </message>
        <message>
            <source>没接导入（组合根还没接上）</source>
            <translation>Import not connected (composition root not wired yet)</translation>
        </message>
        <message>
            <source>目录不存在：%1</source>
            <translation>Folder not found: %1</translation>
        </message>
        <message>
            <source>导入失败</source>
            <translation>Import failed</translation>
        </message>
        <message>
            <source>导入完成：%1 个对位工位</source>
            <translation>Import complete: %1 alignment station(s)</translation>
        </message>
        <message>
            <source>没接对位引擎（组合根还没接上）</source>
            <translation>Alignment engine not connected (composition root not wired yet)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignStatusPanel</name>
        <message>
            <source>右键某个工位：改它某个位置的模板（切到调机态、跳到那个位置的定位节点、预选当前品种）</source>
            <translation>Right-click a workstation: edit the template of one of its positions (switches to setup mode, jumps to that position's locate node, preselects the current product)</translation>
        </message>
        <message>
            <source>对位没有接上（方案里没有对位工位，或组合根还没接）</source>
            <translation>Alignment not connected (no alignment stations in the recipe, or the composition root is not wired yet)</translation>
        </message>
        <message>
            <source>对位 %1 个工位，在跑 %2 个</source>
            <translation>Alignment: %1 station(s), %2 running</translation>
        </message>
        <message>
            <source>，PLC 断开 %1 个</source>
            <translation>, PLC disconnected: %1</translation>
        </message>
        <message>
            <source>改模板</source>
            <translation>Edit template</translation>
        </message>
        <message>
            <source>这个工位没有映射定位节点</source>
            <translation>This workstation has no locate nodes mapped</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignStatusRows</name>
        <message>
            <source>不回复</source>
            <translation>No reply</translation>
        </message>
        <message>
            <source>错误：%1</source>
            <translation>Error: %1</translation>
        </message>
        <message>
            <source>配置告警：%1</source>
            <translation>Configuration warning: %1</translation>
        </message>
        <message>
            <source>通信：%1</source>
            <translation>Communication: %1</translation>
        </message>
        <message>
            <source>指令时间：%1</source>
            <translation>Command time: %1</translation>
        </message>
        <message>
            <source>在线</source>
            <translation>Online</translation>
        </message>
        <message>
            <source>正在连</source>
            <translation>Connecting</translation>
        </message>
        <message>
            <source>断开</source>
            <translation>Disconnected</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>指令</source>
            <translation>Command</translation>
        </message>
        <message>
            <source>结果</source>
            <translation>Results</translation>
        </message>
        <message>
            <source>产品偏差 P（X / Y / θ）</source>
            <translation>Product deviation P (X / Y / θ)</translation>
        </message>
        <message>
            <source>轮次</source>
            <translation>Round</translation>
        </message>
        <message>
            <source>通信</source>
            <translation>Comm</translation>
        </message>
        <message>
            <source>引擎</source>
            <translation>Engine</translation>
        </message>
        <message>
            <source>品种</source>
            <translation>Product</translation>
        </message>
        <message>
            <source>最近指令</source>
            <translation>Last command</translation>
        </message>
        <message>
            <source>耗时 ms</source>
            <translation>Time ms</translation>
        </message>
        <message>
            <source>产品偏差 P</source>
            <translation>Product deviation P</translation>
        </message>
        <message>
            <source>平台偏差 C</source>
            <translation>Stage deviation C</translation>
        </message>
        <message>
            <source>运动量 O</source>
            <translation>Motion O</translation>
        </message>
        <message>
            <source>目标轴位 A</source>
            <translation>Target axis position A</translation>
        </message>
        <message>
            <source>平台位</source>
            <translation>Stage position</translation>
        </message>
        <message>
            <source>运行</source>
            <translation>Running</translation>
        </message>
        <message>
            <source>停止</source>
            <translation>Stop</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignTeachFlow</name>
        <message>
            <source>这个工位的对位引擎没在运行：示教要拍照、读轴位，先在「运行」页启动对位（产线要在跑）</source>
            <translation>The alignment engine of this workstation is not running: teaching takes images and reads the axis position — start alignment on the Run page first (the line must be running)</translation>
        </message>
        <message>
            <source>当前品种没有开启虚拟对象 Mark：在「品种」页打开后再示教</source>
            <translation>The current product has no virtual object Mark enabled: enable it on the Products page, then teach</translation>
        </message>
        <message>
            <source>示教位置 %1 不在 1..%2</source>
            <translation>Teach position %1 is not in 1..%2</translation>
        </message>
        <message>
            <source>位置 %1 没有映射对象 Mark 节点（「工位」页位置映射表）</source>
            <translation>Position %1 has no object Mark node mapped (position map on the Workstation page)</translation>
        </message>
        <message>
            <source>手动输入偏移模式下不搜虚拟对象（切回「在线搜索」）</source>
            <translation>No virtual object search in manual offset mode (switch back to "online search")</translation>
        </message>
        <message>
            <source>位置 %1 没有映射虚拟对象 Mark 节点（「工位」页位置映射表）</source>
            <translation>Position %1 has no virtual object Mark node mapped (position map on the Workstation page)</translation>
        </message>
        <message>
            <source>手动输入偏移只支持不分离的 2 位置工位</source>
            <translation>Manual offset input only supports non-separated 2-position workstations</translation>
        </message>
        <message>
            <source>对象位置 %1 还没有搜索成功：先「搜对象」</source>
            <translation>Object position %1 has not been found yet: run "Search object" first</translation>
        </message>
        <message>
            <source>虚拟对象位置 %1 还没有搜索成功：先「搜虚拟对象」</source>
            <translation>Virtual object position %1 has not been found yet: run "Search virtual object" first</translation>
        </message>
        <message>
            <source>先计算偏移再保存</source>
            <translation>Compute the offsets before saving</translation>
        </message>
        <message>
            <source>搜对象位置 %1</source>
            <translation>search object position %1</translation>
        </message>
        <message>
            <source>搜虚拟对象位置 %1</source>
            <translation>search virtual object position %1</translation>
        </message>
        <message>
            <source>计算偏移</source>
            <translation>compute offsets</translation>
        </message>
        <message>
            <source>按手输偏移计算</source>
            <translation>compute from manual offsets</translation>
        </message>
        <message>
            <source>保存偏移</source>
            <translation>save offsets</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlignWindow</name>
        <message>
            <source>对位</source>
            <translation>Alignment</translation>
        </message>
        <message>
            <source>BV 工位</source>
            <translation>BV station</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>品种</source>
            <translation>Product</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>calibration</translation>
        </message>
        <message>
            <source>导入</source>
            <translation>Import</translation>
        </message>
        <message>
            <source>运行</source>
            <translation>Run</translation>
        </message>
        <message>
            <source>虚拟对象</source>
            <translation>virtual object</translation>
        </message>
        <message>
            <source>对位引擎起停了：%1 作废，请重做</source>
            <translation>The alignment engine was started or stopped: %1 was discarded, please redo it</translation>
        </message>
        <message>
            <source>其它（%1）</source>
            <translation>Other (%1)</translation>
        </message>
        <message>
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
        <message>
            <source>%1（方案里没有）</source>
            <translation>%1 (not in recipe)</translation>
        </message>
        <message>
            <source>BV 工位的结构配置：平台、位置与相机、PLC 通信、平台选项与位置映射。改了停手片刻就校验、写进方案并重装对位；值不合法会整批退回并标红说明。工位标识是运行数据目录名，不能改。</source>
            <translation>Structure of BV stations: stage, positions and cameras, PLC communication, stage options and position mapping. Changes are checked, written to the recipe and the alignment is reloaded after a short pause; invalid values revert the whole batch and are shown in red. The station ID is the runtime data folder name and cannot be changed.</translation>
        </message>
        <message>
            <source>添加工位</source>
            <translation>Add station</translation>
        </message>
        <message>
            <source>删除工位</source>
            <translation>Delete station</translation>
        </message>
        <message>
            <source>显示专家项</source>
            <translation>Show expert items</translation>
        </message>
        <message>
            <source>Quartz 自己加的修正开关（BV 没有、缺省照 BV）：勾上才摆出来</source>
            <translation>Fix switches added by Quartz (not in BV, default as BV): shown only when checked</translation>
        </message>
        <message>
            <source>还没有对位工位：在「导入」页导入 BetterVision 配置，或点「添加工位」。</source>
            <translation>No alignment stations yet: import a BetterVision configuration on the "Import" page, or click "Add station".</translation>
        </message>
        <message>
            <source>位置映射（位置 ↔ Quartz 工位 ↔ Mark 定位节点 ↔ 候补数）</source>
            <translation>Position mapping (position ↔ Quartz station ↔ mark locate node ↔ candidates)</translation>
        </message>
        <message>
            <source>位置</source>
            <translation>Position</translation>
        </message>
        <message>
            <source>模板</source>
            <translation>Template</translation>
        </message>
        <message>
            <source>位置 %1</source>
            <translation>Position %1</translation>
        </message>
        <message>
            <source>（对象）</source>
            <translation> (object)</translation>
        </message>
        <message>
            <source>（目标）</source>
            <translation> (target)</translation>
        </message>
        <message>
            <source>（未映射）</source>
            <translation>(not mapped)</translation>
        </message>
        <message>
            <source>（不做）</source>
            <translation>(none)</translation>
        </message>
        <message>
            <source>%1（工位里没有）</source>
            <translation>%1 (not in station)</translation>
        </message>
        <message>
            <source>改模板</source>
            <translation>Edit template</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>这个位置的映射还没写进方案（停手片刻生效）：生效之后才能改模板</source>
            <translation>This position's mapping is not in the solution yet (takes effect after a short pause): edit the template once it takes effect</translation>
        </message>
        <message>
            <source>切到调机态，编辑区跳到这个位置的定位节点，「BV 模板」条预选对位当前品种的模板 0（框选 / 训练 / 改参数即写回）</source>
            <translation>Switch to setup mode, jump to this position's locate node in the editor; the "BV template" bar preselects template 0 of the current alignment product (framing / training / parameter edits are written back)</translation>
        </message>
        <message>
            <source>删除对位工位</source>
            <translation>Delete alignment station</translation>
        </message>
        <message>
            <source>从方案里删除对位工位「%1」？
它的运行数据（品种、标定）留在盘上不删，重新添加同名工位还能用。</source>
            <translation>Delete alignment station "%1" from the recipe?
Its runtime data (products, calibration) stays on disk; adding a station with the same name uses it again.</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>品种参数改了就写进运行数据，对位引擎下一条指令就用新值（写审计）。补偿值 0..25 不能超过平台选项「补偿上限」；改补偿值不切当前补偿号。当前品种只在对位停着时能切（标定跟着同号）。</source>
            <translation>Product parameters are written to the runtime data as soon as they change; the alignment engine uses the new values from the next command (audited). Offsets 0..25 must not exceed the stage option "Offset limit"; changing an offset does not switch the current offset number. The current product can only be switched while alignment is stopped (calibration follows the same number).</translation>
        </message>
        <message>
            <source>设为当前品种</source>
            <translation>Set as current product</translation>
        </message>
        <message>
            <source>组</source>
            <translation>Group</translation>
        </message>
        <message>
            <source>备注</source>
            <translation>Note</translation>
        </message>
        <message>
            <source>相机号</source>
            <translation>Camera no.</translation>
        </message>
        <message>
            <source>曝光 ms</source>
            <translation>Exposure ms</translation>
        </message>
        <message>
            <source>增益</source>
            <translation>Gain</translation>
        </message>
        <message>
            <source>补偿 0..25</source>
            <translation>Offsets 0..25</translation>
        </message>
        <message>
            <source>下料补偿</source>
            <translation>Unload offsets</translation>
        </message>
        <message>
            <source>目标固定补偿</source>
            <translation>Target fixed offsets</translation>
        </message>
        <message>
            <source>品种级曝光</source>
            <translation>Product exposure</translation>
        </message>
        <message>
            <source>（当前）</source>
            <translation> (current)</translation>
        </message>
        <message>
            <source>没有可显示的品种。</source>
            <translation>No product to show.</translation>
        </message>
        <message>
            <source>0（基础）</source>
            <translation>0 (base)</translation>
        </message>
        <message>
            <source>这个品种没有品种级相机参数：切品种时不改相机</source>
            <translation>This product has no product-level camera parameters: switching products does not change the cameras</translation>
        </message>
        <message>
            <source>「%1」不是数字，已退回</source>
            <translation>"%1" is not a number, reverted</translation>
        </message>
        <message>
            <source>项</source>
            <translation>Item</translation>
        </message>
        <message>
            <source>值</source>
            <translation>Value</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Verdict</translation>
        </message>
        <message>
            <source>走位点</source>
            <translation>Move point</translation>
        </message>
        <message>
            <source>像点 (u, v) px</source>
            <translation>Image point (u, v) px</translation>
        </message>
        <message>
            <source>选 BetterVision 的 VSConfig 目录导入：BV 工位、平台、PLC 形态、品种表、标定与模板记录一起进来，模板按 Model.bmp 重训。导入会整套替换现有对位配置与运行数据（旧数据留在备份里）；失败什么都不动。报告列出导入了什么、补了什么缺省、哪些功能 P1 不执行或不支持。</source>
            <translation>Import a BetterVision VSConfig folder: BV stations, stages, PLC form, product table, calibration and template records come in together; templates are retrained from Model.bmp. Importing replaces the existing alignment configuration and runtime data as a whole (old data is kept in a backup); on failure nothing changes. The report lists what was imported, which defaults were filled, and which features P1 does not execute or support.</translation>
        </message>
        <message>
            <source>…/BetterVision/Bin/x64/VSConfig</source>
            <translation>…/BetterVision/Bin/x64/VSConfig</translation>
        </message>
        <message>
            <source>选择…</source>
            <translation>Choose…</translation>
        </message>
        <message>
            <source>有暂不支持的功能时照样导入、只标记（迁移预演；引擎装配时仍会拒绝）</source>
            <translation>Import anyway and only mark features not supported yet (migration rehearsal; the engine still rejects at assembly)</translation>
        </message>
        <message>
            <source>共用一台相机的各位置用自己的取图变换（须重训模板、重做标定；不勾 = 照 BetterVision：后面的位置沿用前面位置变换好的图）</source>
            <translation>Positions sharing one camera use their own image transfer (templates must be retrained and calibration redone; unchecked = as BetterVision: later positions reuse the image transformed for an earlier position)</translation>
        </message>
        <message>
            <source>BetterVision 里同一台相机的后一个位置直接拿前一个位置旋转 / 镜像 / 预处理过的图（没开「搜索切曝光」时整套沿用第一个位置的），它的模板图与标定都在那个坐标系里。勾上则各位置按自己 CamDisp 的变换导入，从 BV 带来的模板与标定要重做（导入报告逐个点名）</source>
            <translation>In BetterVision a later position of the same camera directly takes the image already rotated / mirrored / preprocessed for an earlier position (without "switch exposure per search" it always uses the first position's), so its template image and calibration live in that coordinate system. When checked, each position is imported with its own CamDisp transfer, and the templates and calibration brought from BV must be redone (the import report names each one)</translation>
        </message>
        <message>
            <source>选择 BetterVision 的 VSConfig 目录</source>
            <translation>Select the BetterVision VSConfig folder</translation>
        </message>
        <message>
            <source>导入 BetterVision 配置</source>
            <translation>Import BetterVision configuration</translation>
        </message>
        <message>
            <source>导入会整套替换现有的 %1 个对位工位的配置与运行数据（品种、标定；旧数据留在备份里）。继续？</source>
            <translation>Importing replaces the configuration and runtime data (products, calibration) of the existing %1 alignment station(s) as a whole (old data is kept in a backup). Continue?</translation>
        </message>
        <message>
            <source>导入成功：%1</source>
            <translation>Import succeeded: %1</translation>
        </message>
        <message>
            <source>替换了现有数据：%1</source>
            <translation>Replaced existing data: %1</translation>
        </message>
        <message>
            <source>新建：%1</source>
            <translation>Created: %1</translation>
        </message>
        <message>
            <source>旧数据备份在：%1</source>
            <translation>Old data backed up in: %1</translation>
        </message>
        <message>
            <source>导入失败（现有对位配置与数据都没动）：%1</source>
            <translation>Import failed (existing alignment configuration and data unchanged): %1</translation>
        </message>
        <message>
            <source>注意：%1</source>
            <translation>Note: %1</translation>
        </message>
        <message>
            <source>启动对位</source>
            <translation>Start alignment</translation>
        </message>
        <message>
            <source>停止对位</source>
            <translation>Stop alignment</translation>
        </message>
        <message>
            <source>启动失败：%1</source>
            <translation>Start failed: %1</translation>
        </message>
        <message>
            <source>停止失败：%1</source>
            <translation>Stop failed: %1</translation>
        </message>
        <message>
            <source>对位引擎运行中</source>
            <translation>Alignment engine running</translation>
        </message>
        <message>
            <source>对位引擎已停止</source>
            <translation>Alignment engine stopped</translation>
        </message>
        <message>
            <source>扩展号</source>
            <translation>Extension</translation>
        </message>
        <message>
            <source>在线搜索虚拟对象</source>
            <translation>Online virtual object search</translation>
        </message>
        <message>
            <source>手动输入偏移</source>
            <translation>Manual offset input</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>对象结果</source>
            <translation>Object result</translation>
        </message>
        <message>
            <source>虚拟对象结果</source>
            <translation>Virtual object result</translation>
        </message>
        <message>
            <source>手输偏移 X mm</source>
            <translation>Manual offset X mm</translation>
        </message>
        <message>
            <source>手输偏移 Y mm</source>
            <translation>Manual offset Y mm</translation>
        </message>
        <message>
            <source>算出的偏移 X / Y mm</source>
            <translation>Computed offset X / Y mm</translation>
        </message>
        <message>
            <source>计算偏移</source>
            <translation>Compute offsets</translation>
        </message>
        <message>
            <source>保存</source>
            <translation>Save</translation>
        </message>
        <message>
            <source>先「搜对象」各位置，再「搜虚拟对象」各位置（或选「手动输入偏移」填偏移），点「计算偏移」，核对后「保存」——偏移按扩展号写进当前品种并落盘。每一步都由对位引擎执行（拍照、读 PLC 当前轴位），不回复 PLC。</source>
            <translation>Search the object at each position first, then the virtual object at each position (or choose "Manual offset input" and enter offsets), click "Compute offsets", check and "Save" — the offsets are written into the current product by extension and saved. Every step is executed by the alignment engine (takes an image, reads the PLC's current axis position) and does not reply to the PLC.</translation>
        </message>
        <message>
            <source>当前品种没有开启虚拟对象 Mark：在「品种」页打开后才能示教（BV 运行页同样不显示这个入口）。</source>
            <translation>The current product has no virtual object Mark enabled: teaching is possible only after enabling it on the Products page (BV's run page likewise hides this entry).</translation>
        </message>
        <message>
            <source>这个工位的运行数据不能用，示教不了。</source>
            <translation>The runtime data of this workstation is unusable; cannot teach.</translation>
        </message>
        <message>
            <source>搜对象</source>
            <translation>Search object</translation>
        </message>
        <message>
            <source>搜虚拟对象</source>
            <translation>Search virtual object</translation>
        </message>
        <message>
            <source>（手输）</source>
            <translation>(manual)</translation>
        </message>
        <message>
            <source>上一步还没做完</source>
            <translation>The previous step is not finished yet</translation>
        </message>
        <message>
            <source>%1 没做：%2</source>
            <translation>%1 not done: %2</translation>
        </message>
        <message>
            <source>正在%1…</source>
            <translation>Running %1…</translation>
        </message>
        <message>
            <source>%1：对位引擎 %2 s 没有回应（引擎停了或卡在别的指令上）；它之后若迟到做完，结果不算进下一步</source>
            <translation>%1: no response from the alignment engine within %2 s (engine stopped or busy with another command); if it finishes late, its result is not taken for the next step</translation>
        </message>
        <message>
            <source>工位 %1 的「%2」已做完：切回 %1 看结果</source>
            <translation>"%2" on workstation %1 has finished: switch back to %1 to see the result</translation>
        </message>
        <message>
            <source>%1 失败：%2</source>
            <translation>%1 failed: %2</translation>
        </message>
        <message>
            <source>偏移算好了：核对后点「保存」（扩展号 %1）</source>
            <translation>Offsets computed: check and click "Save" (extension %1)</translation>
        </message>
        <message>
            <source>虚拟对象偏移已写进当前品种（扩展号 %1）并落盘，对位下一条指令起按它算</source>
            <translation>Virtual object offsets written into the current product (extension %1) and saved; alignment uses them from the next command</translation>
        </message>
        <message>
            <source>%1 完成</source>
            <translation>%1 done</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AsmPositionTable</name>
        <message>
            <source>位置</source>
            <translation>Position</translation>
        </message>
        <message>
            <source>相机</source>
            <translation>Camera</translation>
        </message>
        <message>
            <source>用途</source>
            <translation>Role</translation>
        </message>
        <message>
            <source>点号</source>
            <translation>Point</translation>
        </message>
        <message>
            <source>安装</source>
            <translation>Mount</translation>
        </message>
        <message>
            <source>位置工位</source>
            <translation>Position station</translation>
        </message>
        <message>
            <source>加一行</source>
            <translation>Add Row</translation>
        </message>
        <message>
            <source>加一个拍照位置（最多 16 个）；有点号只配了目标或对象时，新行补上缺的那一个</source>
            <translation>Add a capture position (up to 16); if a point has only a target or only an object, the new row fills in the missing one</translation>
        </message>
        <message>
            <source>删这一行</source>
            <translation>Delete row</translation>
        </message>
        <message>
            <source>删选中的那一行（没选中删最后一行；至少留 1 行）</source>
            <translation>Delete the selected row (the last row if none is selected; at least 1 row stays)</translation>
        </message>
        <message>
            <source>%1（不在方案里）</source>
            <translation>%1 (not in the solution)</translation>
        </message>
        <message>
            <source>目标</source>
            <translation>target</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>固定</source>
            <translation>Fixed</translation>
        </message>
        <message>
            <source>随动</source>
            <translation>Follow</translation>
        </message>
        <message>
            <source>随动安装（相机装在运动轴上）在 Q10 做</source>
            <translation>Follow mounting (camera on a motion axis) comes in Q10</translation>
        </message>
        <message>
            <source>改动停手后生效…</source>
            <translation>Changes take effect once you stop editing…</translation>
        </message>
        <message>
            <source>与方案里的表一样，没有要生效的改动</source>
            <translation>Same as the table in the solution; nothing to apply</translation>
        </message>
        <message>
            <source>还不能生效：%1</source>
            <translation>Cannot take effect yet: %1</translation>
        </message>
        <message>
            <source>没接上：组合根没给改表入口</source>
            <translation>Not connected: the composition root provided no table-edit entry</translation>
        </message>
        <message>
            <source>没改成：%1</source>
            <translation>Not changed: %1</translation>
        </message>
        <message>
            <source>已生效：主干与位置工位已按新表重生成</source>
            <translation>Applied: the trunk and position stations were regenerated from the new table</translation>
        </message>
        <message>
            <source>表已生效，但：%1</source>
            <translation>The table was applied, but: %1</translation>
        </message>
        <message>
            <source>拍照位置表 · %1 个位置 · %2 点 · %3 台相机</source>
            <translation>Capture position table · %1 position(s) · %2 point(s) · %3 camera(s)</translation>
        </message>
        <message>
            <source>有改动未生效</source>
            <translation>Changes not yet applied</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AsmStageBoard</name>
        <message>
            <source>手动触发「%1」（与 PLC 命令字同一条路：触发中枢 → 装配工位）</source>
            <translation>Trigger "%1" manually (same path as the PLC command word: trigger hub → assembly station)</translation>
        </message>
        <message>
            <source>机器人</source>
            <translation>Robot</translation>
        </message>
        <message>
            <source>机器人请求在 Q9 接入</source>
            <translation>Robot requests arrive in Q9</translation>
        </message>
        <message>
            <source>品种</source>
            <translation>Product</translation>
        </message>
        <message>
            <source>没接上：组合根没给改表入口</source>
            <translation>Not connected: the composition root provided no table-edit entry</translation>
        </message>
        <message>
            <source>主干由工艺模板「引导贴装」生成并锁定：结构随拍照位置表变，节点只改参数——点卡片在右栏改，改了就生效</source>
            <translation>The trunk is generated from the "guide and place" process template and locked: its structure follows the capture position table and only node parameters can be changed. Click a card and edit it in the right column; changes apply immediately</translation>
        </message>
        <message>
            <source>门：本轮动作是上面这几个时放行这一段（条件节点，参数随主干生成）</source>
            <translation>Gate: lets this section run when the current action is one of those listed (a condition node whose parameters are generated with the trunk)</translation>
        </message>
        <message>
            <source>装配界面没接上组合根（无头或测试宿主）</source>
            <translation>The assembly view is not connected to the composition root (headless or test host)</translation>
        </message>
        <message>
            <source>没接上：组合根没给触发入口</source>
            <translation>Not connected: the composition root provided no trigger entry</translation>
        </message>
        <message>
            <source>已触发「%1」</source>
            <translation>Triggered "%1"</translation>
        </message>
        <message>
            <source>「%1」没发出去：%2</source>
            <translation>"%1" was not sent: %2</translation>
        </message>
        <message>
            <source>没接上：组合根没给换品种入口</source>
            <translation>Not connected: the composition root provided no product-change entry</translation>
        </message>
        <message>
            <source>当前品种：%1</source>
            <translation>Current product: %1</translation>
        </message>
        <message>
            <source>换品种没成：%1</source>
            <translation>Product change failed: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AsmTracePanel</name>
        <message>
            <source>选中左边一次触发，这里画它走过的工步</source>
            <translation>Select a trigger on the left to draw the steps it went through</translation>
        </message>
        <message>
            <source>时刻</source>
            <translation>Time</translation>
        </message>
        <message>
            <source>动作</source>
            <translation>Action</translation>
        </message>
        <message>
            <source>来源</source>
            <translation>Source</translation>
        </message>
        <message>
            <source>结果</source>
            <translation>Results</translation>
        </message>
        <message>
            <source>耗时</source>
            <translation>Time</translation>
        </message>
        <message>
            <source>还没有触发：在阶段板上按一个动作，这里记下它走过的工步</source>
            <translation>No triggers yet: press an action on the stage board and its steps are recorded here</translation>
        </message>
        <message>
            <source>选中左边一次触发看它的时间轴</source>
            <translation>Select a trigger on the left to see its timeline</translation>
        </message>
        <message>
            <source>#%1 %2（%3）· %4 · %5</source>
            <translation>#%1 %2 (%3) · %4 · %5</translation>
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
        <name>quartz::ui::BvTemplateBar</name>
        <message>
            <source>品种</source>
            <translation>Product</translation>
        </message>
        <message>
            <source>编辑哪个品种的模板（缺省 = 对位当前品种）。这个位置没有模板的品种也列着，选它再点「新建」</source>
            <translation>Which product's template to edit (default = current alignment product). Products without a template at this position are listed too: pick one, then click "New"</translation>
        </message>
        <message>
            <source>模板槽</source>
            <translation>Template slot</translation>
        </message>
        <message>
            <source>模板 0 = 基准，候补 1–4 = 模板 0 找不到时依次试的候补（BV 候选 0–4）</source>
            <translation>Template 0 = base; candidates 1–4 = tried in turn when template 0 is not found (BV candidates 0–4)</translation>
        </message>
        <message>
            <source>新建</source>
            <translation>New</translation>
        </message>
        <message>
            <source>拷当前这份</source>
            <translation>Copy the current one</translation>
        </message>
        <message>
            <source>BV 新建缺省（没有训练图）</source>
            <translation>BV default (no training image)</translation>
        </message>
        <message>
            <source>下拉选中的那一份还没有模板时建它：新品种拷当前品种的整套、新候补拷本品种的模板 0；或从 BV 新建缺省起</source>
            <translation>Create the slot selected in the drop-downs when it has no template yet: a new product copies the whole set of the current product, a new candidate copies template 0 of its product; or start from the BV defaults</translation>
        </message>
        <message>
            <source>清掉</source>
            <translation>Clear</translation>
        </message>
        <message>
            <source>清掉这个候补</source>
            <translation>Clear this candidate</translation>
        </message>
        <message>
            <source>删除本品种在这里的模板</source>
            <translation>Delete this product's templates here</translation>
        </message>
        <message>
            <source>预览卡尺</source>
            <translation>Preview calipers</translation>
        </message>
        <message>
            <source>本地运行到这个节点：大图上画出每把卡尺随粗定位结果搬过去之后的位置（产线画面不画）</source>
            <translation>Run locally up to this node: the main image shows where every caliper lands after following the coarse-locate result (the production view does not draw them)</translation>
        </message>
        <message>
            <source>精定位参数（改一格校验一格，改了即写回）</source>
            <translation>Fine-locate parameters (each cell is validated on edit and written back immediately)</translation>
        </message>
        <message>
            <source>参数</source>
            <translation>Parameters</translation>
        </message>
        <message>
            <source>值</source>
            <translation>Value</translation>
        </message>
        <message>
            <source>不分品种（顶层模板）</source>
            <translation>Not per product (top-level template)</translation>
        </message>
        <message>
            <source>读不出</source>
            <translation>Unreadable</translation>
        </message>
        <message>
            <source>（空）</source>
            <translation> (empty)</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>是</source>
            <translation>Yes</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::BvTemplateEdit</name>
        <message>
            <source>模板 0</source>
            <translation>Template 0</translation>
        </message>
        <message>
            <source>候补 %1</source>
            <translation>Candidate %1</translation>
        </message>
        <message>
            <source>品种模板不是 JSON 对象：%1</source>
            <translation>Product templates is not a JSON object: %1</translation>
        </message>
        <message>
            <source>品种模板的键「%1」不是品种下标</source>
            <translation>Key "%1" of the product templates is not a product index</translation>
        </message>
        <message>
            <source>品种 %1 的模板集不是 JSON 对象</source>
            <translation>The template set of product %1 is not a JSON object</translation>
        </message>
        <message>
            <source>没有这一份模板：品种 %1 · 槽 %2</source>
            <translation>No such template: product %1 · slot %2</translation>
        </message>
        <message>
            <source>品种 %1 还没有模板 0，先建它再建候补</source>
            <translation>Product %1 has no template 0 yet: create it before its candidates</translation>
        </message>
        <message>
            <source>模板 0 不能清掉：要去掉这个品种在这里的模板，用「删除本品种模板」</source>
            <translation>Template 0 cannot be cleared: to remove this product's templates here, use "Delete this product's templates"</translation>
        </message>
        <message>
            <source>品种 %1 的%2本来就没有模板</source>
            <translation>%2 of product %1 has no template anyway</translation>
        </message>
        <message>
            <source>找线</source>
            <translation>find line</translation>
        </message>
        <message>
            <source>找圆</source>
            <translation>Find Circle</translation>
        </message>
        <message>
            <source>卡尺数</source>
            <translation>Calipers</translation>
        </message>
        <message>
            <source>起点 X</source>
            <translation>Start X</translation>
        </message>
        <message>
            <source>起点 Y</source>
            <translation>Start Y</translation>
        </message>
        <message>
            <source>终点 X</source>
            <translation>End X</translation>
        </message>
        <message>
            <source>终点 Y</source>
            <translation>End Y</translation>
        </message>
        <message>
            <source>搜索长</source>
            <translation>Search length</translation>
        </message>
        <message>
            <source>投影长</source>
            <translation>Projection length</translation>
        </message>
        <message>
            <source>搜索方向（弧度）</source>
            <translation>Search direction (rad)</translation>
        </message>
        <message>
            <source>对比度</source>
            <translation>contrast</translation>
        </message>
        <message>
            <source>滤波半宽</source>
            <translation>Filter half width</translation>
        </message>
        <message>
            <source>剔除点数</source>
            <translation>Outliers removed</translation>
        </message>
        <message>
            <source>极性（0 暗→亮 / 1 亮→暗 / 2 不关心）</source>
            <translation>Polarity (0 dark→light / 1 light→dark / 2 any)</translation>
        </message>
        <message>
            <source>按分数排序</source>
            <translation>Sort by score</translation>
        </message>
        <message>
            <source>双边缘</source>
            <translation>Dual edge</translation>
        </message>
        <message>
            <source>拟合点序号</source>
            <translation>Fit point index</translation>
        </message>
        <message>
            <source>逐卡尺掩模（1 = 不用）</source>
            <translation>Per-caliper mask (1 = unused)</translation>
        </message>
        <message>
            <source>灰度管控</source>
            <translation>Gray judgement</translation>
        </message>
        <message>
            <source>启用</source>
            <translation>enabled</translation>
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
            <source>起始</source>
            <translation>Start</translation>
        </message>
        <message>
            <source>跨度</source>
            <translation>Span</translation>
        </message>
        <message>
            <source>中心 X</source>
            <translation>Center X</translation>
        </message>
        <message>
            <source>中心 Y</source>
            <translation>Center Y</translation>
        </message>
        <message>
            <source>半径</source>
            <translation>radius</translation>
        </message>
        <message>
            <source>起始角（弧度）</source>
            <translation>Arc start (rad)</translation>
        </message>
        <message>
            <source>张角（弧度）</source>
            <translation>Arc span (rad)</translation>
        </message>
        <message>
            <source>离心搜索</source>
            <translation>Outward search</translation>
        </message>
        <message>
            <source>角度类型（0 任意 / 1 水平 / 2 垂直）</source>
            <translation>Angle type (0 any / 1 horizontal / 2 vertical)</translation>
        </message>
        <message>
            <source>夹角与返回角</source>
            <translation>Corner angle and returned angle</translation>
        </message>
        <message>
            <source>夹角检测</source>
            <translation>Corner angle check</translation>
        </message>
        <message>
            <source>夹角真值（度）</source>
            <translation>Corner angle nominal (deg)</translation>
        </message>
        <message>
            <source>波动范围（度）</source>
            <translation>Tolerance (deg)</translation>
        </message>
        <message>
            <source>夹角处理（0 判定 / 1 修正线 1 / 2 修正线 2）</source>
            <translation>Corner angle handling (0 judge / 1 correct line 1 / 2 correct line 2)</translation>
        </message>
        <message>
            <source>返回角（0 粗定位 / 1 线 1 / 2 线 2）</source>
            <translation>Returned angle (0 coarse locate / 1 line 1 / 2 line 2)</translation>
        </message>
        <message>
            <source>灰度检测</source>
            <translation>Gray inspection</translation>
        </message>
        <message>
            <source>X 长</source>
            <translation>X length</translation>
        </message>
        <message>
            <source>Y 长</source>
            <translation>Y length</translation>
        </message>
        <message>
            <source>旋转（弧度）</source>
            <translation>Rotation (rad)</translation>
        </message>
        <message>
            <source>斜切（弧度）</source>
            <translation>Skew (rad)</translation>
        </message>
        <message>
            <source>均值上下限</source>
            <translation>Mean range</translation>
        </message>
        <message>
            <source>均值下限</source>
            <translation>Mean min</translation>
        </message>
        <message>
            <source>均值上限</source>
            <translation>Mean max</translation>
        </message>
        <message>
            <source>标准差上下限</source>
            <translation>Std-dev range</translation>
        </message>
        <message>
            <source>标准差下限</source>
            <translation>Std-dev min</translation>
        </message>
        <message>
            <source>标准差上限</source>
            <translation>Std-dev max</translation>
        </message>
        <message>
            <source>找线预处理</source>
            <translation>Line pre-filter</translation>
        </message>
        <message>
            <source>方式</source>
            <translation>Mode</translation>
        </message>
        <message>
            <source>半宽</source>
            <translation>Half width</translation>
        </message>
        <message>
            <source>输出模式（0 圆心 / 1 水平直径 / 2 竖直直径）</source>
            <translation>Output mode (0 center / 1 horizontal diameter / 2 vertical diameter)</translation>
        </message>
        <message>
            <source>圆心偏移</source>
            <translation>Center offset</translation>
        </message>
        <message>
            <source>坐标系（0 直角 / 1 极坐标）</source>
            <translation>Coordinates (0 Cartesian / 1 polar)</translation>
        </message>
        <message>
            <source>偏移方式（0 像素 / 1 半径倍）</source>
            <translation>Offset mode (0 pixels / 1 radius multiples)</translation>
        </message>
        <message>
            <source>偏移 X（像素）</source>
            <translation>Offset X (px)</translation>
        </message>
        <message>
            <source>偏移 Y（像素）</source>
            <translation>Offset Y (px)</translation>
        </message>
        <message>
            <source>偏移 X（半径倍）</source>
            <translation>Offset X (radius multiples)</translation>
        </message>
        <message>
            <source>偏移 Y（半径倍）</source>
            <translation>Offset Y (radius multiples)</translation>
        </message>
        <message>
            <source>极角（度）</source>
            <translation>Polar angle (deg)</translation>
        </message>
        <message>
            <source>半径检测</source>
            <translation>Radius inspection</translation>
        </message>
        <message>
            <source>输出模式（0..10）</source>
            <translation>Output mode (0..10)</translation>
        </message>
        <message>
            <source>检查模板</source>
            <translation>Check template</translation>
        </message>
        <message>
            <source>区域训练框</source>
            <translation>Region training box</translation>
        </message>
        <message>
            <source>几何训练框</source>
            <translation>Geometric training box</translation>
        </message>
        <message>
            <source>左</source>
            <translation>Left</translation>
        </message>
        <message>
            <source>上</source>
            <translation>Top</translation>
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
            <source>参考点 X</source>
            <translation>Reference point X</translation>
        </message>
        <message>
            <source>参考点 Y</source>
            <translation>Reference point Y</translation>
        </message>
        <message>
            <source>最粗金字塔层</source>
            <translation>Coarsest pyramid level</translation>
        </message>
        <message>
            <source>精度（1 / 2 / 4）</source>
            <translation>Accuracy (1 / 2 / 4)</translation>
        </message>
        <message>
            <source>训练角下限</source>
            <translation>Training angle min</translation>
        </message>
        <message>
            <source>训练角上限</source>
            <translation>Training angle max</translation>
        </message>
        <message>
            <source>对称周期</source>
            <translation>Symmetry period</translation>
        </message>
        <message>
            <source>颗粒度</source>
            <translation>Granularity</translation>
        </message>
        <message>
            <source>对比度阈值</source>
            <translation>Contrast threshold</translation>
        </message>
        <message>
            <source>最短轮廓</source>
            <translation>Minimum contour length</translation>
        </message>
        <message>
            <source>个数</source>
            <translation>count</translation>
        </message>
        <message>
            <source>相似度</source>
            <translation>Similarity</translation>
        </message>
        <message>
            <source>搜索角下限</source>
            <translation>Search angle min</translation>
        </message>
        <message>
            <source>搜索角上限</source>
            <translation>Search angle max</translation>
        </message>
        <message>
            <source>缩放下限</source>
            <translation>Scale min</translation>
        </message>
        <message>
            <source>缩放上限</source>
            <translation>Scale max</translation>
        </message>
        <message>
            <source>清晰度复核</source>
            <translation>Sharpness check</translation>
        </message>
        <message>
            <source>清晰度阈值</source>
            <translation>Sharpness threshold</translation>
        </message>
        <message>
            <source>「%1」不是 是 / 否（也认 1 / 0）</source>
            <translation>"%1" is not yes / no (1 / 0 also accepted)</translation>
        </message>
        <message>
            <source>「%1」不是数</source>
            <translation>"%1" is not a number</translation>
        </message>
        <message>
            <source>掩模只收 1 / 0，「%1」认不出</source>
            <translation>The mask only accepts 1 / 0; "%1" is not recognized</translation>
        </message>
        <message>
            <source>这一格不能直接改</source>
            <translation>This cell cannot be edited directly</translation>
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
            <source>目标</source>
            <translation>target</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>object</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>calibration</translation>
        </message>
        <message>
            <source>虚拟对象</source>
            <translation>virtual object</translation>
        </message>
        <message>
            <source>位置 %1 · %2（%3）</source>
            <translation>Position %1 · %2 (%3)</translation>
        </message>
        <message>
            <source>品种 %1</source>
            <translation>Product %1</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source> · 当前</source>
            <translation> · current</translation>
        </message>
        <message>
            <source> · 无模板</source>
            <translation> · no template</translation>
        </message>
        <message>
            <source>按品种编辑模板没有接上（组合根没注入钩子）</source>
            <translation>Per-product template editing is not wired (the composition root did not inject the hooks)</translation>
        </message>
        <message>
            <source>顶层模板 0</source>
            <translation>Top-level template 0</translation>
        </message>
        <message>
            <source>品种 %1 · %2</source>
            <translation>Product %1 · %2</translation>
        </message>
        <message>
            <source>%1 还没有模板：先新建</source>
            <translation>%1 has no template yet: create it first</translation>
        </message>
        <message>
            <source>（没记过编辑目标）</source>
            <translation>(no edit target recorded)</translation>
        </message>
        <message>
            <source>编辑目标切到 %1（载入 %2 个模板参数）</source>
            <translation>Edit target switched to %1 (%2 template parameters loaded)</translation>
        </message>
        <message>
            <source>记录编辑目标 %1（缓冲与它一致，没有载入参数）</source>
            <translation>Recorded edit target %1 (the buffer already matches it; no parameters loaded)</translation>
        </message>
        <message>
            <source>还不知道下面这套参数属于哪个品种的哪一份：先在「BV 模板」条上选品种 / 模板槽（这次改动没写回）</source>
            <translation>Not known which product/slot the parameters below belong to: pick a product / template slot on the "BV template" bar first (this change was not written back)</translation>
        </message>
        <message>
            <source>%1 没有写回：%2</source>
            <translation>%1 was not written back: %2</translation>
        </message>
        <message>
            <source>这个节点不分品种（品种模板为空）：先「新建品种模板」</source>
            <translation>This node is not per product (product templates are empty): use "New product template" first</translation>
        </message>
        <message>
            <source>没写回的改动已丢弃：%1</source>
            <translation>Unwritten changes were discarded: %1</translation>
        </message>
        <message>
            <source>%1 已经有模板了</source>
            <translation>%1 already has a template</translation>
        </message>
        <message>
            <source>%1 没有建成：%2</source>
            <translation>%1 was not created: %2</translation>
        </message>
        <message>
            <source>这个节点不分品种（品种模板为空）</source>
            <translation>This node is not per product (product templates are empty)</translation>
        </message>
        <message>
            <source>品种 %1 在这里本来就没有模板</source>
            <translation>Product %1 has no template here anyway</translation>
        </message>
        <message>
            <source>品种 %1 在这里没有模板</source>
            <translation>Product %1 has no templates here</translation>
        </message>
        <message>
            <source>目的品种号 %1 不对</source>
            <translation>Destination product %1 is invalid</translation>
        </message>
        <message>
            <source>工具类型 %1 没有精定位段</source>
            <translation>Tool type %1 has no fine stage</translation>
        </message>
        <message>
            <source>精定位参数里没有 %1</source>
            <translation>The fine-locate parameters have no %1</translation>
        </message>
        <message>
            <source>曝光 %1 ms</source>
            <translation>exposure %1 ms</translation>
        </message>
        <message>
            <source>增益 %1</source>
            <translation>gain %1</translation>
        </message>
        <message>
            <source>该模板在产线按 %1 取图，当前预览帧没有切换，训练前请确认图像一致</source>
            <translation>On the line this template is grabbed with %1; the current preview frame was not switched - make sure the image matches before training</translation>
        </message>
        <message>
            <source> / </source>
            <translation> / </translation>
        </message>
        <message>
            <source>训练图按这一份自己的 Gamma %1 变换；产线按指令起始候补的 Gamma 取图并跨指令沿用，两者不同时以产线为准核对图像</source>
            <translation>The training image is transformed with this slot's own Gamma %1; production grabs with the Gamma of the command's starting candidate and keeps it across commands. When they differ, check the image against production</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>这个节点开了取图变换（旋转 / 镜像 / Bayer / 形态学 / Gamma）：训练与掩模要在变换后的图上做，请在主界面调机态「BV 模板」条上训练 / 画掩模（这里只读）</source>
            <translation>This node has an image transform enabled (rotation / mirror / Bayer / morphology / Gamma): training and masks must be done on the transformed image; train / draw masks on the "BV template" bar of the main window in setup mode (read-only here)</translation>
        </message>
        <message>
            <source>这个节点按品种管模板：按品种的模板请在主界面调机态「BV 模板」条上改（这里只读）</source>
            <translation>This node keeps templates per product: edit per-product templates on the "BV template" bar of the main window in setup mode (read-only here)</translation>
        </message>
        <message>
            <source>取图变换没同步到同一位置的：%1</source>
            <translation>Image transform not synced to these nodes at the same position: %1</translation>
        </message>
        <message>
            <source>品种 %1：再点一次「删除本品种在这里的模板」确认——这是最后一个品种模板，删掉后这个节点不分品种，下面这套参数成为所有品种共用的模板</source>
            <translation>Product %1: click "Delete this product's template here" again to confirm - this is the last product template; after deletion the node no longer keeps templates per product and the parameters below become the template shared by all products</translation>
        </message>
        <message>
            <source>品种 %1：再点一次「删除本品种在这里的模板」确认删掉它在这个位置的整套模板（拍照会报未训练）</source>
            <translation>Product %1: click "Delete this product's template here" again to confirm deleting its whole template set at this position (grabbing will report untrained)</translation>
        </message>
        <message>
            <source>品种 %1 的%2：再点一次「清掉这个候补」确认清掉</source>
            <translation>Product %1 %2: click "Clear this candidate" again to confirm</translation>
        </message>
        <message>
            <source>再点一次「新建」确认：这个节点改成按品种管模板，将为品种 %1 生成按品种模板（各拷一份现在这套）</source>
            <translation>Click "New" again to confirm: this node will keep templates per product and per-product templates will be generated for products %1 (each a copy of the current set)</translation>
        </message>
        <message>
            <source>品种 %1 改用 BV 缺省、产线拍它会报未训练；再点一次「新建」确认：这个节点改成按品种管模板，将为品种 %2 生成按品种模板（其余各拷一份现在这套）</source>
            <translation>Product %1 will use the BV defaults and production will report it as untrained; click "New" again to confirm: this node switches to per-product templates, generating per-product templates for products %2 (the others each copy the current set)</translation>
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
            <source>码自带坐标 → 可拍不全</source>
            <translation>Codes carry coordinates → partial views OK</translation>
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
            <source>编码棋盘格标定</source>
            <translation>Coded checkerboard calibration</translation>
        </message>
        <message>
            <source>DataMatrix 编码棋盘格（如 BH-CF240）：每个码自带格坐标，板可以拍不全、不要板描述文件，填格距即可。其余与标定板标定相同，同样纠正畸变。</source>
            <translation>DataMatrix-coded checkerboard (e.g. BH-CF240): every code carries its grid coordinates, so the plate may be partly out of view and no plate description file is needed — just enter the cell pitch. Otherwise the same as plate calibration, and it corrects distortion as well.</translation>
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
            <source>相邻两个角点的间距，看板上印的标称（BH-CF240 是 1 mm）</source>
            <translation>Distance between neighboring corners, as printed on the plate (1 mm for BH-CF240)</translation>
        </message>
        <message>
            <source>格距（编码棋盘格）</source>
            <translation>Cell pitch (coded checkerboard)</translation>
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
            <source>从放置面量到标志点所在板面（含基材）。两项都填 0 = 就在板面上量</source>
            <translation>Measured from the resting surface to the plate surface carrying the marks (including the substrate). Enter 0 for both = measure on the plate surface</translation>
        </message>
        <message>
            <source>从同一放置面量到工件被测面；被测面低于放置面（如凹槽底）填负数</source>
            <translation>Measured from the same resting surface to the part's measured surface; enter a negative value if it is below the resting surface (e.g. a groove bottom)</translation>
        </message>
        <message>
            <source>标定板厚度</source>
            <translation>Plate thickness</translation>
        </message>
        <message>
            <source>工件被测面高度</source>
            <translation>Part measured-surface height</translation>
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
            <source>编码棋盘格暂不支持留出法：请用下面的实物校验</source>
            <translation>Hold-out validation is not supported for coded checkerboards yet: use the physical check below</translation>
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
            <source>  原因：%1</source>
            <translation>  Reason: %1</translation>
        </message>
        <message>
            <source>  勉强检出：%1</source>
            <translation>  Barely detected: %1</translation>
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
            <source>编码棋盘格至少要 3 张不同姿态的图（现在 %1 张）</source>
            <translation>A coded checkerboard needs at least 3 images in different poses (now %1)</translation>
        </message>
        <message>
            <source>格距要大于 0 mm（看板上的标称，如 1 mm）</source>
            <translation>The cell pitch must be greater than 0 mm (see the plate's nominal value, e.g. 1 mm)</translation>
        </message>
        <message>
            <source>编码棋盘格求解失败</source>
            <translation>Coded checkerboard solving failed</translation>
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
        <message>
            <source>对位设置</source>
            <translation>Alignment Settings</translation>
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
            <source>模拟（缺省）</source>
            <translation>Simulated (default)</translation>
        </message>
        <message>
            <source>模拟</source>
            <translation>Simulated</translation>
        </message>
        <message>
            <source>未装配：还没重装</source>
            <translation>Not assembled: not rebuilt yet</translation>
        </message>
        <message>
            <source>未装配：%1</source>
            <translation>Not assembled: %1</translation>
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
            <source>%1 没写进相机：%2</source>
            <translation>%1 was not written to the camera: %2</translation>
        </message>
        <message>
            <source>%1 没写进方案：%2</source>
            <translation>%1 was not written into the solution: %2</translation>
        </message>
        <message>
            <source>%1 = %2 已写进方案，停手后重装相机生效</source>
            <translation>%1 = %2 written into the solution; it takes effect when the camera is rebuilt after you stop editing</translation>
        </message>
        <message>
            <source>%1 = %2 已写进方案，下次打开相机生效</source>
            <translation>%1 = %2 written into the solution; it takes effect the next time the camera is opened</translation>
        </message>
        <message>
            <source>%1 = %2 已生效</source>
            <translation>%1 = %2 is in effect</translation>
        </message>
        <message>
            <source>结构参数（%1）已写进方案，重装失败，下次重装（重启、换型）时生效</source>
            <translation>Structural parameters (%1) were written into the solution, but the rebuild failed; they take effect at the next rebuild (restart or recipe switch)</translation>
        </message>
        <message>
            <source>已加入方案并绑到 %2（名为 %1），但重装失败：下次重装（重启、换型或在「工位」页再改一格）时生效</source>
            <translation>Added to the solution and bound to %2 (named %1), but the rebuild failed: it takes effect at the next rebuild (restart, recipe switch, or another change on the "Stations" page)</translation>
        </message>
        <message>
            <source>每个工位用哪台相机、怎么触发。一台相机被几个工位共用时，它们的触发必须一致（相机只有一份触发设置）。改了停手片刻就自动生效：先检查能不能装配，过了才写进方案并重装工位。IO 触发：选 IO 设备、输入线与沿；结果输出：每条记录按 OK / NG 在对应线上打一个脉冲（不接 = 不打）。</source>
            <translation>Which camera each station uses and how it is triggered. When several stations share one camera their triggers must match (the camera has only one trigger setting). Changes take effect shortly after you stop editing: the assembly is checked first, and only then written to the recipe and the stations rebuilt. IO trigger: choose the IO device, input line and edge; result output: each record pulses the OK / NG line (not wired = no pulse).</translation>
        </message>
        <message>
            <source>没有改动</source>
            <translation>No changes</translation>
        </message>
        <message>
            <source>改了结构参数（%1），已重装生效</source>
            <translation>Structural parameters changed (%1); rebuilt and in effect</translation>
        </message>
        <message>
            <source>%1（现在没有相机）</source>
            <translation>%1 (no camera now)</translation>
        </message>
        <message>
            <source>%1（换掉现在的 %2）</source>
            <translation>%1 (replaces the current %2)</translation>
        </message>
        <message>
            <source>——图像源现在是文件 / 文件夹，会改成相机取图</source>
            <translation> — the image source is a file / folder now and will be switched to camera capture</translation>
        </message>
        <message>
            <source>先不绑（相机先不打开，以后在「工位」页绑）</source>
            <translation>Do not bind yet (the camera stays closed; bind it later on the "Stations" page)</translation>
        </message>
        <message>
            <source>把 %1 绑到哪个工位</source>
            <translation>Bind %1 to which station</translation>
        </message>
        <message>
            <source>绑上就按这个工位打开相机，马上能预览、改参数：</source>
            <translation>Once bound, the camera opens for that station, and you can preview and change parameters right away:</translation>
        </message>
        <message>
            <source>绑到 %1 后打不开：%2；退回原来的绑定也失败了：%3（请到「工位」页手动改回）</source>
            <translation>After binding to %1 the camera could not be opened: %2; restoring the previous binding also failed: %3 (change it back by hand on the "Stations" page)</translation>
        </message>
        <message>
            <source>绑到 %1 后打不开：%2；已退回原来的绑定，但重装也失败了：%3</source>
            <translation>After binding to %1 the camera could not be opened: %2; the previous binding was restored, but the rebuild also failed: %3</translation>
        </message>
        <message>
            <source>绑到 %1 后打不开：%2；已退回原来的绑定，运行已恢复。问题解决后到「工位」页再绑</source>
            <translation>After binding to %1 the camera could not be opened: %2; the previous binding was restored and the runtime is back. Bind it again on the "Stations" page once the problem is fixed</translation>
        </message>
        <message>
            <source>已加入方案（名为 %1），但没绑上：%2</source>
            <translation>Added to the solution (named %1), but could not bind it: %2</translation>
        </message>
        <message>
            <source>已加入方案，名为 %1；还没绑工位，相机先不打开——到「工位」页绑定后生效</source>
            <translation>Added to the solution as %1; it is not bound to a station yet, so the camera stays closed — bind it on the "Stations" page to take effect</translation>
        </message>
        <message>
            <source>已加入方案并绑到 %2（名为 %1），已重装：可以预览、改参数了</source>
            <translation>Added to the solution and bound to %2 (named %1), rebuilt: you can preview and change parameters now</translation>
        </message>
        <message>
            <source>已应用 %1 项并重装生效</source>
            <translation>Applied %1 item(s); rebuilt and in effect</translation>
        </message>
        <message>
            <source>重装失败</source>
            <translation>Rebuild failed</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>从相机重读当前值（改了的值会马上写进去，不用点应用）</source>
            <translation>Re-read the current values from the camera (changed values are written right away; there is no Apply)</translation>
        </message>
        <message>
            <source>先在「发现的相机」里选一台还没在方案里的</source>
            <translation>First select a camera in "Found Cameras" that is not in the recipe yet</translation>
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
            <source>停手片刻就应用并重装…</source>
            <translation>Applying and rebuilding shortly after you stop editing…</translation>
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
            <source>已应用 %1 项（写进方案），重装失败；下次重装（重启、换型或再改一格）时生效</source>
            <translation>Applied %1 item(s) (written into the solution), but the rebuild failed; they take effect at the next rebuild (restart, recipe switch, or another change)</translation>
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
            <source>③ 试跑，看结果</source>
            <translation>③ Run a trial, see the result</translation>
        </message>
        <message>
            <source>调机态中间下半就是流程画布，编辑区顶栏的「添加工具…」按目的选：有没有 / 在哪里 / 多大 / 有没有缺陷 / 读码 / 读字…
不知道该加什么：在目的那一栏点「按这个目的生成骨架」，一键搭出「图像源 → 位置修正 → … → 判定」这条链，再逐个调参。</source>
            <translation>In setup mode the lower half of the center is the flow canvas; "Add Tool…" on the editor bar picks by purpose: presence / position / size / defects / read codes / read text…
Not sure what to add: in the purpose column click "Build a Skeleton for This Purpose" to build the chain "Image Source → Position Correction → … → Judge" in one go, then tune each node.</translation>
        </message>
        <message>
            <source>顶栏「启动」让产线跑起来，右栏判定块与检查项表随件刷新；SPC 图看趋势。
调参时开「模板设置」：改一个参数停手半秒就自动「运行到此」，图上立刻看到效果。生产态里工程师还能双击检查项直接改上下限，或在左栏双击节点直接改模板（改动当场生效，「取消」退回）。</source>
            <translation>"Start" on the top bar gets the line running; the verdict block and check item table on the right refresh with each part; the SPC chart shows the trend.
When tuning, open "Template Setup": pause for half a second after changing a parameter and it automatically runs "Run to Here", so you see the effect on the image right away. In run mode engineers can also double-click a check item to change its limits directly, or double-click a node in the left bar to change its template directly (changes take effect immediately; "Cancel" rolls them back).</translation>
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
            <source>已按「%1」搭好骨架：%2——逐个点开就能调参（改了就生效）</source>
            <translation>Skeleton built for "%1": %2 — open each node to adjust its parameters (changes take effect immediately)</translation>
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
            <source>已写进「%1」。拖手柄或改上面的数字微调，松手就生效；好了点「完成」，「取消」退回框之前</source>
            <translation>Written into "%1". Drag the handles or edit the numbers above to fine-tune; it takes effect when you release. Click "Done" when finished, "Cancel" to go back to before the box</translation>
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
            <source>流程</source>
            <translation>Flow</translation>
        </message>
        <message>
            <source>正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」</source>
            <translation>Editing the mask / clutter region: click "Done" or "Cancel" on the editing bar first</translation>
        </message>
        <message>
            <source>切不过去形状：%1</source>
            <translation>Could not switch the shape: %1</translation>
        </message>
        <message>
            <source>拖「%1」的手柄或改上面的数字，松手就生效；好了点「完成」，「取消」退回改之前</source>
            <translation>Drag the handles of "%1" or edit the numbers above; it takes effect when you release. Click "Done" when finished, "Cancel" to go back to before the change</translation>
        </message>
        <message>
            <source>在图上按住拖出「%1」的框，松手就写进参数</source>
            <translation>Press and drag on the image to draw the box for "%1"; it is written into the parameter when you release</translation>
        </message>
        <message>
            <source>「%1」原来没有设过，保留刚画的框</source>
            <translation>"%1" was never set before; keeping the box you just drew</translation>
        </message>
        <message>
            <source>已把「%1」退回到框之前</source>
            <translation>Reverted "%1" to before the box</translation>
        </message>
        <message>
            <source>改动写进了编辑缓冲，但模板清单没同步上：%1</source>
            <translation>The change went into the edit buffer, but the template list was not updated: %1</translation>
        </message>
        <message>
            <source>正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」再训练</source>
            <translation>Editing the mask / clutter region: click "Done" or "Cancel" on the editing bar before training</translation>
        </message>
        <message>
            <source>试跑进行中，等它跑完再训练</source>
            <translation>A trial run is in progress; train after it finishes</translation>
        </message>
        <message>
            <source>训练失败：%1</source>
            <translation>Training failed: %1</translation>
        </message>
        <message>
            <source>已保存参考图 %1；</source>
            <translation>Saved reference image %1; </translation>
        </message>
        <message>
            <source>已经在编辑了：先点编辑条上的「完成」或「取消」</source>
            <translation>Already editing: click "Done" or "Cancel" on the editing bar first</translation>
        </message>
        <message>
            <source>「%1」还没有参考图：先点「训练」，掩模 / 负区域是画在参考图上的</source>
            <translation>"%1" has no reference image yet: click "Train" first; the mask / clutter region is drawn on the reference image</translation>
        </message>
        <message>
            <source>正在编辑「%1」的负区域（画在参考图上）：画完点编辑条上的「完成」保存并重训</source>
            <translation>Editing the clutter region of "%1" (drawn on the reference image): click "Done" on the editing bar to save and retrain</translation>
        </message>
        <message>
            <source>正在编辑「%1」的掩模（画在参考图上）：画完点编辑条上的「完成」保存并重训</source>
            <translation>Editing the mask of "%1" (drawn on the reference image): click "Done" on the editing bar to save and retrain</translation>
        </message>
        <message>
            <source>已保存%1并提交重训；</source>
            <translation>Saved the %1 and submitted retraining; </translation>
        </message>
        <message>
            <source>工位「%1」画布上有改动没能生效（原因见编辑区顶栏）。</source>
            <translation>Station "%1" has canvas changes that did not take effect (see the reason in the editor's top bar).</translation>
        </message>
        <message>
            <source>再试一次 = 重新写进方案；丢弃 = 退回方案里现在那一份；取消 = 留在这里继续改。</source>
            <translation>Try again = write them into the solution again; Discard = go back to the version currently in the solution; Cancel = stay here and keep editing.</translation>
        </message>
        <message>
            <source>再试一次</source>
            <translation>Try again</translation>
        </message>
        <message>
            <source>编辑器此刻在「%1」，无法替「%2」写入画布上的改动——请先在编辑器切到那个工位</source>
            <translation>The editor is on "%1" right now and cannot write the canvas changes for "%2" — switch the editor to that station first</translation>
        </message>
        <message>
            <source>画布上的改动没能写进方案，具体原因看编辑区顶栏的提示行</source>
            <translation>The canvas changes could not be written into the solution; see the hint line in the editor's top bar for the reason</translation>
        </message>
        <message>
            <source>当前身份不能改流程：画布上的改动没有生效（草稿留着，换工程师账号登录后再动一下画布即可写进去）</source>
            <translation>The current role cannot change the flow: the canvas changes did not take effect (the draft is kept; sign in as an engineer and touch the canvas again to write them in)</translation>
        </message>
        <message>
            <source>这次改动没有生效：%1</source>
            <translation>This change did not take effect: %1</translation>
        </message>
        <message>
            <source>改动已生效，但引入了 %1 处引用错误（看卡片右下角的红标 / 日志「引用体检」）</source>
            <translation>The change took effect, but it introduced %1 reference error(s) (see the red marks at the bottom right of the cards / the "reference check" log)</translation>
        </message>
        <message>
            <source>正在把运行切到新流程…</source>
            <translation>Switching the runtime to the new flow…</translation>
        </message>
        <message>
            <source>运行没能切到新流程：%1</source>
            <translation>The runtime could not switch to the new flow: %1</translation>
        </message>
        <message>
            <source>产线已停下。修好原因后点「启动」，会再按新流程重装一次。</source>
            <translation>The line has stopped. Fix the cause and click "Start"; it will rebuild with the new flow once more.</translation>
        </message>
        <message>
            <source>运行已切到新流程</source>
            <translation>The runtime is now on the new flow</translation>
        </message>
        <message>
            <source>「%1」：参数在右侧；重新建模点「训练」，或点图像上方的「ROI」重框模型区</source>
            <translation>"%1": parameters are on the right; to rebuild the model click "Train", or click "ROI" above the image to redraw the model region</translation>
        </message>
        <message>
            <source>训练图与参数都没变，没有重训（这一份上次若训练失败，节点按同一输入重试一次）；</source>
            <translation>Training image and parameters unchanged; not retrained (if this slot failed to train last time, the node retries once with the same input); </translation>
        </message>
        <message>
            <source>「%1」：参数在右侧；要框区域点图像上方的「ROI」</source>
            <translation>"%1": parameters are on the right; to draw a region click "ROI" above the image</translation>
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
            <source>装配主干是锁定的：结构由拍照位置表生成，这里只能改参数（点阶段板上的卡片）</source>
            <translation>The assembly trunk is locked: its structure is generated from the capture position table, so only parameters can be changed here (click a card on the stage board)</translation>
        </message>
        <message>
            <source>正在图上编辑 ROI：请先点「确定」或「取消」，再切换工位</source>
            <translation>Editing an ROI on the image: click "OK" or "Cancel" first, then switch stations</translation>
        </message>
        <message>
            <source>方案已换：推迟着的按品种模板改动作废（没写进新方案，已记审计）：%1</source>
            <translation>Solution changed: deferred per-product template edits were discarded (not written into the new solution; recorded in the audit log): %1</translation>
        </message>
        <message>
            <source>换型 / 导入前</source>
            <translation>Before recipe switch / import</translation>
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
            <source>装配工位不在编辑区试跑：用阶段板上的动作按钮跑（拍目标 / 拍对象 / 计算 / 复检 / 全流程）</source>
            <translation>Assembly stations are not trial-run in the editor: run them with the action buttons on the stage board (Snap target / Snap object / Compute / Recheck / Full cycle)</translation>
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
            <source>关编辑器</source>
            <translation>Closing the editor</translation>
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
        <message>
            <source>找不到「%1/%2」：方案里没有这个节点，或者正在框选 / 编辑掩模（先收尾）</source>
            <translation>Cannot find "%1/%2": the node is not in the solution, or framing / mask editing is in progress (finish it first)</translation>
        </message>
        <message>
            <source>「%1」不是 BV 粗定位节点：参数在右侧</source>
            <translation>"%1" is not a BV coarse-locate node: its parameters are on the right</translation>
        </message>
        <message>
            <source>「%1」：在右侧「BV 模板」条上选品种与模板槽，框选 / 训练 / 改参数即写回</source>
            <translation>"%1": pick the product and template slot on the "BV template" bar at the right; framing / training / parameter edits are written back</translation>
        </message>
        <message>
            <source>取图变换失败（%1）：这次按相机原图做，坐标会对不上</source>
            <translation>Image transfer failed (%1): this time the raw camera image is used and the coordinates will not match</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>对位指令结束了，但这几处改动没能写回、已作废：%1</source>
            <translation>The alignment command has finished, but these edits could not be written back and were discarded: %1</translation>
        </message>
        <message>
            <source>%1 / %2 / 品种 %3 · %4</source>
            <translation>%1 / %2 / product %3 · %4</translation>
        </message>
        <message>
            <source>方案已换</source>
            <translation>solution changed</translation>
        </message>
        <message>
            <source>节点已不在或不再按品种</source>
            <translation>node is gone or no longer per-product</translation>
        </message>
        <message>
            <source>编辑目标已变</source>
            <translation>edit target changed</translation>
        </message>
        <message>
            <source>缓冲已被别处换掉</source>
            <translation>buffer was replaced elsewhere</translation>
        </message>
        <message>
            <source>%1：这几处按品种模板的改动没写回（已记审计）：%2</source>
            <translation>%1: these per-product template edits were not written back (recorded in the audit log): %2</translation>
        </message>
        <message>
            <source>先在「BV 模板」条上选品种 / 模板槽：还不知道这套参数属于哪一份，框选 / 训练 / 掩模不动手</source>
            <translation>First choose a product / template slot on the "BV Template" bar: it is not known which template these parameters belong to, so ROI drawing / training / masking will not start</translation>
        </message>
        <message>
            <source>取图变换是位置级的：已同步到同一位置的 %1</source>
            <translation>The image transform is per position: synced to %1 at the same position</translation>
        </message>
        <message>
            <source>品种动作已改模板，未写回的改动作废：%1</source>
            <translation>A product action changed the templates; unwritten edits were discarded: %1</translation>
        </message>
        <message>
            <source>改动只进了画布这套参数，没写回品种模板：%1</source>
            <translation>The change only reached the canvas parameters and was not written back to the product templates: %1</translation>
        </message>
        <message>
            <source>当前身份不能改模板</source>
            <translation>The current user cannot edit templates</translation>
        </message>
        <message>
            <source>正在编辑掩模：先点编辑条上的「完成」或「取消」</source>
            <translation>Editing the mask: click "Done" or "Cancel" on the edit bar first</translation>
        </message>
        <message>
            <source>对位指令进行中，请稍后：换品种 / 槽、新建、清掉、删品种都等这条指令结束再做</source>
            <translation>Alignment command in progress, please wait: switching product / slot, creating, clearing and deleting products all wait until this command finishes</translation>
        </message>
        <message>
            <source>按品种编辑模板没有接上（组合根没注入钩子）：只能改下面这套顶层参数</source>
            <translation>Per-product template editing is not wired (the composition root did not inject the hooks): only the top-level parameters below can be edited</translation>
        </message>
        <message>
            <source>…共 %1 个</source>
            <translation>... %1 in total</translation>
        </message>
        <message>
            <source>下面这套参数与它记的那一份品种模板对不上，已按品种模板重载（没写回的改动丢了：%1）</source>
            <translation>The parameters below did not match the product template they belong to and were reloaded from it (changes not written back were lost: %1)</translation>
        </message>
        <message>
            <source>正在编辑 品种 %1 · %2：下面的模板参数、框选、训练、掩模都改这一份，改了即写回，产线下一拍生效</source>
            <translation>Editing product %1 · %2: the template parameters below, framing, training and masks all change this one; changes are written back and take effect on the next shot</translation>
        </message>
        <message>
            <source>还没选编辑目标（下拉停在对位当前品种）：在条上选一下品种 / 模板槽才开始写回，现在改的不会写进任何品种</source>
            <translation>No edit target chosen yet (the dropdown shows the current alignment product): pick a product / template slot on the bar to start writing back; changes made now go into no product</translation>
        </message>
        <message>
            <source>不分品种：下面的模板参数就是产线在用的那一份（要按品种管，点「新建」建品种模板）</source>
            <translation>Not per product: the template parameters below are the ones production uses (to manage them per product, click "New" to create product templates)</translation>
        </message>
        <message>
            <source>；这个位置开了取图变换（旋转 / 镜像 / Gamma / 形态学），框选与训练在变换后的图上做</source>
            <translation>; this position has an image transfer (rotation / mirror / gamma / morphology): framing and training happen on the transferred image</translation>
        </message>
        <message>
            <source>对位指令进行中，改动将在本指令结束后写回；</source>
            <translation>Alignment command in progress; changes will be written back when this command ends; </translation>
        </message>
        <message>
            <source>品种 %1 在这个位置还没有模板：点「新建」建它（拷当前品种的整套 / BV 新建缺省）</source>
            <translation>Product %1 has no template at this position yet: click "New" to create it (copy the whole set of the current product / BV defaults)</translation>
        </message>
        <message>
            <source>品种 %1 的%2还没有模板：点「新建」建它（拷本品种的模板 0 / BV 新建缺省）</source>
            <translation>%2 of product %1 has no template yet: click "New" to create it (copy template 0 of the product / BV defaults)</translation>
        </message>
        <message>
            <source>正在编辑 品种 %1 · %2</source>
            <translation>Editing product %1 · %2</translation>
        </message>
        <message>
            <source>已换到 品种 %1 · %2；下面这套参数里没写回的改动被换掉了：%3</source>
            <translation>Switched to product %1 · %2; unwritten edits in the parameters below were replaced: %3</translation>
        </message>
        <message>
            <source>已新建 品种 %1 · %2（拷的当前这份）</source>
            <translation>Created product %1 · %2 (copied from the current one)</translation>
        </message>
        <message>
            <source>已新建 品种 %1 · %2（BV 新建缺省，还没有训练图：框训练框或点「训练」）</source>
            <translation>Created product %1 · %2 (BV defaults, no training image yet: frame the training box or click "Train")</translation>
        </message>
        <message>
            <source>已清掉 品种 %1 的%2</source>
            <translation>Cleared %2 of product %1</translation>
        </message>
        <message>
            <source>已删除品种 %1 在这个位置的模板（切到它拍照会报未训练）</source>
            <translation>Deleted the templates of product %1 at this position (shots of that product will report untrained)</translation>
        </message>
        <message>
            <source>已删除品种 %1 在这个位置的模板：这是最后一个，节点不分品种了，下面这套参数是所有品种共用的模板</source>
            <translation>Deleted product %1's template at this position: it was the last one, the node no longer keeps templates per product and the parameters below are the template shared by all products</translation>
        </message>
        <message>
            <source>已改精定位 %1（点「预览卡尺」看卡尺落在哪）</source>
            <translation>Fine-locate %1 changed (click "Preview calipers" to see where the calipers land)</translation>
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
        <name>quartz::ui::ImagePyramid</name>
        <message>
            <source>不支持的像素类型 %1（只显示 byte / int1 / int2 / uint2 / int4 / int8 / real）</source>
            <translation>Unsupported pixel type %1 (only byte / int1 / int2 / uint2 / int4 / int8 / real are displayed)</translation>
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
            <source>用户表不可用（与备份都读不出），暂时无法登录，产线照常以操作员运行。请联系管理员处理（见报警与日志）</source>
            <translation>The user table is unavailable (neither it nor its backup can be read), so login is unavailable for now; the line keeps running as operator. Contact an administrator (see alarms and the log)</translation>
        </message>
        <message>
            <source>用户名或口令不对</source>
            <translation>Wrong user name or password</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ManualPickBar</name>
        <message>
            <source>确认</source>
            <translation>Acknowledge</translation>
        </message>
        <message>
            <source>放弃</source>
            <translation>Give up</translation>
        </message>
        <message>
            <source>用这个点作为该位置的 Mark（按成功回复 PLC，BV 手动选点同样按成功回报）</source>
            <translation>Use this point as the position's Mark (replies success to the PLC; BV manual pick also reports success)</translation>
        </message>
        <message>
            <source>不选了：这条指令整体按定位失败回复 PLC（BV 对话框点取消同样整体失败）</source>
            <translation>Give up: the command fails as a search failure and replies to the PLC (cancelling the BV dialog fails as a whole too)</translation>
        </message>
        <message>
            <source>还有 %1 个排队</source>
            <translation>%1 more queued</translation>
        </message>
        <message>
            <source>已点：列 %1 · 行 %2（可再点改，点「确认」交出）</source>
            <translation>Picked: column %1 · row %2 (click again to change, then "Confirm")</translation>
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
            <source>写资产文件失败：%1</source>
            <translation>Failed to write asset file: %1</translation>
        </message>
        <message>
            <source>写资产文件失败：未知异常</source>
            <translation>Failed to write asset file: unknown exception</translation>
        </message>
        <message>
            <source>读回刚写的资产文件失败：%1</source>
            <translation>Failed to read back the asset file just written: %1</translation>
        </message>
        <message>
            <source>%1/%2 的训练图与参数都没变：没有重训（这一份上次若训练失败，下一轮按同一输入重试一次）</source>
            <translation>Training image and parameters of %1/%2 unchanged: not retrained (if this slot failed to train last time, it retries once with the same input next cycle)</translation>
        </message>
        <message>
            <source>资产文件 %1 内容已损坏，替换失败：%2</source>
            <translation>Asset file %1 is corrupted and could not be replaced: %2</translation>
        </message>
        <message>
            <source>资产文件改名失败：%1</source>
            <translation>Failed to rename asset file: %1</translation>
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
            <source>区域运算失败，画面没有更新：%1</source>
            <translation>Region operation failed; the view was not updated: %1</translation>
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
            <source>区域运算失败，%1没有保存：%2</source>
            <translation>Region operation failed; %1 was not saved: %2</translation>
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
            <source>取图变换是位置级的：已同步到同一位置的 %1</source>
            <translation>The image transform is per position: synced to %1 at the same position</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>Quartz 节点设置 · %1 · %2</source>
            <translation>Quartz Node Setup · %1 · %2</translation>
        </message>
        <message>
            <source>这个节点按品种管模板：训练框 / 搜索框 / 训练 / 掩模 / 精定位请在主界面调机态「BV 模板」条上改（这里只读），节点级参数照常改</source>
            <translation>This node keeps templates per product: edit the training box / search box / training / mask / fine location on the "BV template" bar of the main window in setup mode (read-only here); node-level parameters can be edited as usual</translation>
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
            <source>节点「%1」还没写进方案，看编辑区顶栏的提示</source>
            <translation>Node "%1" has not been written into the solution yet; see the hint in the editor's top bar</translation>
        </message>
        <message>
            <source>方案里没有节点「%1」——它可能刚被改名或删掉了</source>
            <translation>The solution has no node "%1" — it may have just been renamed or deleted</translation>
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
            <source>整幅图放回视野正中（同双击图像）</source>
            <translation>Put the whole image back in the middle of the view (same as double-clicking the image)</translation>
        </message>
        <message>
            <source>收起手柄——改动在每次松手时已经生效</source>
            <translation>Put the handles away — changes already took effect each time you released</translation>
        </message>
        <message>
            <source>退回到开始框之前的样子</source>
            <translation>Go back to how it was before you started boxing</translation>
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
            <source>%1 %2（%3）</source>
            <translation>%1 %2 (%3)</translation>
        </message>
        <message>
            <source>%1 %2（换成%3）</source>
            <translation>%1 %2 (switch to %3)</translation>
        </message>
        <message>
            <source>这个节点没有要框的区域</source>
            <translation>This node has no region to box</translation>
        </message>
        <message>
            <source>在图上拖出「%1」的框（%2）；点 ▾ 选别的区域或形状</source>
            <translation>Drag out the box for "%1" on the image (%2); click ▾ to pick another region or shape</translation>
        </message>
        <message>
            <source>正在框「%1」：拖边角改大小、拖中间挪位置，松手就生效</source>
            <translation>Boxing "%1": drag the corners to resize and the middle to move; it takes effect when you release</translation>
        </message>
        <message>
            <source>完成</source>
            <translation>Done</translation>
        </message>
        <message>
            <source>缩小一档（同滚轮）</source>
            <translation>Zoom out one step (same as the wheel)</translation>
        </message>
        <message>
            <source>放大一档（同滚轮）</source>
            <translation>Zoom in one step (same as the wheel)</translation>
        </message>
        <message>
            <source>适应</source>
            <translation>Fit</translation>
        </message>
        <message>
            <source>椭圆</source>
            <translation>ellipse</translation>
        </message>
        <message>
            <source>圆环</source>
            <translation>Ring</translation>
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
            <source>没有写入：%1</source>
            <translation>Not written: %1</translation>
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
            <source>（编辑器里有这个名字，但还没写进方案——看编辑区顶栏的原因，或填运行中的名字）</source>
            <translation>(the editor has this name, but it has not been written into the solution yet — see the reason in the editor's top bar, or use the running name)</translation>
        </message>
        <message>
            <source>（编辑器里有这个名字，但还没写进方案）</source>
            <translation>(the editor has this name, but it has not been written into the solution yet)</translation>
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
            <source>%1（算子 %2）</source>
            <translation>%1 (operator %2)</translation>
        </message>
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
            <source>改模板要进调机态并能改参数：需要工程师或管理员登录</source>
            <translation>Editing templates requires setup mode and parameter editing: log in as engineer or administrator</translation>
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
            <source>手动选点已确认：列 %1 · 行 %2</source>
            <translation>Manual pick confirmed: column %1 · row %2</translation>
        </message>
        <message>
            <source>改对位设置</source>
            <translation>change alignment settings</translation>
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
            <source>这里没有编辑区，改不了模板</source>
            <translation>There is no editor here; templates cannot be edited</translation>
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
            <source>生产画面上没有摆工位栏：到调机态的「界面」里把它勾出来，再点一个节点</source>
            <translation>The run screen has no station bar: tick it in "Layout" in setup mode, then click a node</translation>
        </message>
        <message>
            <source>装配主干工步没有模板设置：在右栏属性面板改参数，跑用阶段板上的动作按钮</source>
            <translation>Assembly trunk steps have no Template Setup: change parameters in the property panel on the right, and run with the action buttons on the stage board</translation>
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
            <source>BV 导入整批换过了工位：编辑区里那份没生效的草稿已作废，画布已按导入后的方案重读</source>
            <translation>The BV import replaced the stations: the draft in the editor that had not taken effect was discarded and the canvas was reloaded from the imported solution</translation>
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
            <source>装配节拍（不开相机）</source>
            <translation>Assembly tick (no camera)</translation>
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
            <source>手动选点已撤销（对位引擎超时或停止）：这条指令按定位失败回复了 PLC</source>
            <translation>Manual pick withdrawn (alignment engine timed out or stopped): the command replied search failure to the PLC</translation>
        </message>
        <message>
            <source>这一格还没有画面：等待失败那一帧或放弃</source>
            <translation>This tile has no image yet: wait for the failed frame or abandon</translation>
        </message>
        <message>
            <source>等待失败那一帧：画面上还是别的帧（点了也不能确认），那一帧到了自动换上</source>
            <translation>Waiting for the failed frame: the tile still shows another frame (a point there cannot be confirmed); it is swapped in automatically when it arrives</translation>
        </message>
        <message>
            <source>工位「%1」不在本机画面上：请放弃或等超时</source>
            <translation>Station "%1" is not on this machine's screen: give up or wait for the timeout</translation>
        </message>
        <message>
            <source>在工位「%1」那一格的图上点 Mark 中心（节点 %2）</source>
            <translation>Click the Mark center on the image of station "%1" (node %2)</translation>
        </message>
        <message>
            <source>手动选点到时没有确认：按定位失败回复了 PLC</source>
            <translation>Manual pick was not confirmed in time: replied search failure to the PLC</translation>
        </message>
        <message>
            <source>PLC 切换显示：%1——手动选点进行中，点完再切</source>
            <translation>PLC display switch: %1 — a manual pick is in progress, switching after it ends</translation>
        </message>
        <message>
            <source>PLC 切换显示：全部工位</source>
            <translation>PLC display switch: all stations</translation>
        </message>
        <message>
            <source>PLC 切换显示：%1</source>
            <translation>PLC display switch: %1</translation>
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
            <source>对位</source>
            <translation>Alignment</translation>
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
        <message>
            <source>工位 %1 是从机工位，本机不装配，不能绑本机相机</source>
            <translation>Station %1 is a slave station; it is not assembled on this machine and cannot use a local camera</translation>
        </message>
        <message>
            <source>绑在 %1，但图像源是文件 / 文件夹，不开相机</source>
            <translation>bound to %1, but its image source is a file / folder, so the camera is not opened</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>只有从机工位在用，本机不装配</source>
            <translation>only slave stations use it; not assembled on this machine</translation>
        </message>
        <message>
            <source>没绑到工位</source>
            <translation>not bound to a station</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StationGrid</name>
        <message>
            <source>显示全部</source>
            <translation>Show all</translation>
        </message>
        <message>
            <source>◀ 上一页</source>
            <translation>◀ Previous</translation>
        </message>
        <message>
            <source>下一页 ▶</source>
            <translation>Next ▶</translation>
        </message>
        <message>
            <source>只显示 %1（PLC 切换显示）</source>
            <translation>Showing only %1 (PLC display switch)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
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
            <source>按天删：「留 N 天」= 今天与之前的 N-1 天。剩余不足时绝不删 NG——剩余可能是别的程序占的，不拿证据去换；删完仍不够就停止存图并报警。系统日期可疑（比上次见到的晚很多天）时按天清理自动暂停，到「状态」页确认后恢复。每台相机在写的张数会从相机的像素池里扣块，改了要重启软件才生效；其余立即生效。</source>
            <translation>Deletion by age: "keep N days" = today and the N-1 days before. NG is never deleted when free space runs low — the space may be taken by other programs, and evidence is not traded for it; if still not enough after deleting, image saving stops and an alarm is raised. When the system date looks wrong (many days later than last seen), cleanup by age pauses automatically and resumes after you confirm on the "Status" page. The number of images being written per camera is taken out of the camera's pixel pool; changing it takes effect after restarting the software; everything else takes effect immediately.</translation>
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
        <message>
            <source>模板列表是空的，请在「模板设置」里整理</source>
            <translation>The template list is empty; tidy it up in "Template Setup"</translation>
        </message>
        <message>
            <source>%1；请在「模板设置」里修好模板列表</source>
            <translation>%1; fix the template list in "Template Setup"</translation>
        </message>
        <message>
            <source>这个节点挂了 %1 份模板，认不出现在改的是哪一份——先在「模板设置」里选中要改的那份</source>
            <translation>This node has %1 templates and it cannot tell which one is being edited: select the one to edit in "Template Setup" first</translation>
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
            <source>识别印刷字符；开「字模比对」再逐字查印刷质量（缺笔、多墨、糊字）</source>
            <translation>Reads printed characters; turn on "Template verification" to also check print quality character by character (missing strokes, extra ink, smearing)</translation>
        </message>
        <message>
            <source>字模</source>
            <translation>glyph template</translation>
        </message>
        <message>
            <source>印刷质量</source>
            <translation>print quality</translation>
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
            <source>深度学习分类</source>
            <translation>DL Classification</translation>
        </message>
        <message>
            <source>用姊妹项目导出的分类交付包判「这是哪一类」：良品 / 各类次品</source>
            <translation>Uses a classification delivery package exported by QuartzDeepLearningTool to decide "which class is this": good / each kind of defect</translation>
        </message>
        <message>
            <source>深度学习</source>
            <translation>deep learning</translation>
        </message>
        <message>
            <source>AI</source>
            <translation>AI</translation>
        </message>
        <message>
            <source>分类</source>
            <translation>classification</translation>
        </message>
        <message>
            <source>DL</source>
            <translation>DL</translation>
        </message>
        <message>
            <source>深度学习异常检测</source>
            <translation>DL Anomaly Detection</translation>
        </message>
        <message>
            <source>只用良品训练的模型给一个异常分数：分数超过阈值就是没见过的样子</source>
            <translation>A model trained on good parts only gives an anomaly score: above the threshold means it has never seen anything like it</translation>
        </message>
        <message>
            <source>异常</source>
            <translation>anomaly</translation>
        </message>
        <message>
            <source>深度学习分割</source>
            <translation>DL Segmentation</translation>
        </message>
        <message>
            <source>模型逐像素判类别，量每类缺陷的面积：划伤、亮点各有多大</source>
            <translation>The model classifies every pixel and measures the area of each defect class: how large the scratches and bright spots are</translation>
        </message>
        <message>
            <source>趋势边缘</source>
            <translation>Trend Edge</translation>
        </message>
        <message>
            <source>沿一条边逐点找边位置，看它的走势：哪一段缺了 / 鼓了、哪里突然跳了（缺口、毛刺、崩边）</source>
            <translation>Probes an edge point by point and looks at its trend: which stretch is missing or bulging, where it suddenly jumps (chips, burrs, broken edges)</translation>
        </message>
        <message>
            <source>趋势</source>
            <translation>trend</translation>
        </message>
        <message>
            <source>BV 粗定位</source>
            <translation>BV Rough Locate</translation>
        </message>
        <message>
            <source>复刻 BetterVision 基础粗定位工具（101）：区域 / 几何 / 固定点三选一，带第二参考点与候补模板，给对位用</source>
            <translation>Replica of the BetterVision base rough locate tool (101): region / geometry / fixed point, with a second reference point and candidate templates, for alignment</translation>
        </message>
        <message>
            <source>BV</source>
            <translation>BV</translation>
        </message>
        <message>
            <source>BetterVision</source>
            <translation>BetterVision</translation>
        </message>
        <message>
            <source>基础粗定位</source>
            <translation>Base rough locate</translation>
        </message>
        <message>
            <source>对位</source>
            <translation>Alignment</translation>
        </message>
        <message>
            <source>Mark</source>
            <translation>Mark</translation>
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
            <source>对位</source>
            <translation>Alignment</translation>
        </message>
        <message>
            <source>BetterVision 对位：工位与平台、PLC 形态、品种补偿与精度、标定结果、导入 BV 配置、起停对位</source>
            <translation>BetterVision alignment: stations and stages, PLC form, product offsets and precision, calibration results, import BV configuration, start/stop alignment</translation>
        </message>
        <message>
            <source>模板设置</source>
            <translation>Template Setup</translation>
        </message>
        <message>
            <source>为选中的节点打开模板设置：建模、ROI、掩模、判定。产线跑着也能改，改动当场生效，「取消」退回；要「改参数」权限</source>
            <translation>Open template setup for the selected node: model, ROI, mask, judging. You can change it while the line runs; changes take effect immediately and "Cancel" rolls them back. Requires the "Change Parameters" permission</translation>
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
            <source>——%1</source>
            <translation> — %1</translation>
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
            <source>写不了 %1：%2</source>
            <translation>Cannot write %1: %2</translation>
        </message>
        <message>
            <source>写 %1 没写全：%2</source>
            <translation>Writing %1 was incomplete: %2</translation>
        </message>
        <message>
            <source>替换 %1 失败：%2</source>
            <translation>Replacing %1 failed: %2</translation>
        </message>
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
            <source>用户表目录建不了：%1</source>
            <translation>Cannot create the user table folder: %1</translation>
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
            <source>X</source>
            <translation>X</translation>
        </message>
        <message>
            <source>Y</source>
            <translation>Y</translation>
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
            <source>角度</source>
            <translation>angle</translation>
        </message>
        <message>
            <source>长</source>
            <translation>L</translation>
        </message>
        <message>
            <source>半径</source>
            <translation>radius</translation>
        </message>
        <message>
            <source>长半轴</source>
            <translation>Semi-major</translation>
        </message>
        <message>
            <source>短半轴</source>
            <translation>Semi-minor</translation>
        </message>
        <message>
            <source>内半径</source>
            <translation>Inner r</translation>
        </message>
        <message>
            <source>外半径</source>
            <translation>Outer r</translation>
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
    <context>
        <name>quartz::vision::RecipeManager</name>
        <message>
            <source>%1（文件是更新版本存的，未能检查）</source>
            <translation>%1 (saved by a newer version, could not be checked)</translation>
        </message>
        <message>
            <source>没有 %1 号方案</source>
            <translation>No recipe with number %1</translation>
        </message>
        <message>
            <source>配方名不能是空的</source>
            <translation>The recipe name cannot be empty</translation>
        </message>
        <message>
            <source>还不知道方案目录在哪（没扫过）</source>
            <translation>The recipe folder is not known yet (it has not been scanned)</translation>
        </message>
        <message>
            <source>已经有一份叫「%1」的配方了（%2）。换个名字，或者先把那一份删掉</source>
            <translation>A recipe named "%1" already exists (%2). Choose another name, or delete that one first</translation>
        </message>
        <message>
            <source>建不了流程目录 %1：%2</source>
            <translation>Cannot create flow folder %1: %2</translation>
        </message>
        <message>
            <source>流程存不下来（%1）：%2</source>
            <translation>Cannot save the flow (%1): %2</translation>
        </message>
        <message>
            <source>配方存不下来：%1</source>
            <translation>Cannot save the recipe: %1</translation>
        </message>
        <message>
            <source>配方已存好，但这几份资产没拷过去：%1。在新配方上重新训练这些节点之前，它们与旧配方共用同一批文件</source>
            <translation>The recipe is saved, but these assets were not copied: %1. Until these nodes are retrained on the new recipe, they share the same files with the old recipe</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>正在跑的配方不能删。先切到别的配方，再回来删这一份</source>
            <translation>The running recipe cannot be deleted. Switch to another recipe first, then come back and delete this one</translation>
        </message>
        <message>
            <source>配方文件已经不在了：%1</source>
            <translation>The recipe file no longer exists: %1</translation>
        </message>
        <message>
            <source>删除中止：编号没能固化（%1）。不固化就删会让其后所有型号号前移，PLC 型号表会对不上</source>
            <translation>Deletion aborted: the numbers could not be written into the recipe files (%1). Deleting without that would shift every later model number down by one, and the PLC model table would no longer match</translation>
        </message>
        <message>
            <source>删不掉 %1：%2</source>
            <translation>Cannot delete %1: %2</translation>
        </message>
        <message>
            <source>打不开 %1：%2</source>
            <translation>Cannot open %1: %2</translation>
        </message>
        <message>
            <source>%1 不是合法 JSON，改不了名</source>
            <translation>%1 is not valid JSON and cannot be renamed</translation>
        </message>
        <message>
            <source>写不了 %1：%2</source>
            <translation>Cannot write %1: %2</translation>
        </message>
        <message>
            <source>保存失败：%1</source>
            <translation>Save failed: %1</translation>
        </message>
        <message>
            <source>换型能力尚未就绪（装配器未注入）</source>
            <translation>Changeover is not available yet (no assembler injected)</translation>
        </message>
        <message>
            <source>换型中止：当前配方有未存的改动，保存失败（%1）。产线未停</source>
            <translation>Changeover aborted: the current recipe has unsaved changes and saving them failed (%1). The line was not stopped</translation>
        </message>
        <message>
            <source>换型中止：停机失败（%1）</source>
            <translation>Changeover aborted: stopping the line failed (%1)</translation>
        </message>
        <message>
            <source>换型失败：读不了 %1（%2）</source>
            <translation>Changeover failed: cannot read %1 (%2)</translation>
        </message>
        <message>
            <source>；且回滚失败：%1</source>
            <translation>; rollback also failed: %1</translation>
        </message>
        <message>
            <source>换型失败：%1 装配不了（%2）</source>
            <translation>Changeover failed: %1 cannot be assembled (%2)</translation>
        </message>
        <message>
            <source>换型失败：%1 启动不了（%2）</source>
            <translation>Changeover failed: %1 cannot be started (%2)</translation>
        </message>
        <message>
            <source>恢复原方案内容失败：%1</source>
            <translation>Failed to restore the original recipe content: %1</translation>
        </message>
        <message>
            <source>按原方案重新装配失败：%1</source>
            <translation>Failed to reassemble the original recipe: %1</translation>
        </message>
        <message>
            <source>按原方案重新启动失败：%1</source>
            <translation>Failed to restart the original recipe: %1</translation>
        </message>
    </context>
</TS>
