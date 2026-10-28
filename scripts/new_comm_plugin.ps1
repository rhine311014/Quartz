# 20261020 ZJH Q15c-P3（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R6，取舍 C-k / C-l）：通讯插件脚手架。
# 通讯插件是 C 边界（src/12通讯插件/CommAbi.h，不链 Qt、不链 HALCON），出厂示例「事件记录」（src/12通讯插件/插件/事件记录/EventLogger.cpp）就是一份能跑的完整实现——
# 本脚本把它复制成新插件：改插件名、版本、说明、实例结构体名，-Control 时能力加上控制；生成 CMakeLists.txt（quartz_add_comm_plugin，产物落 plugins/comm）；登记到根 CMakeLists.txt。
# 生成的插件能加载、能在设备窗口「通讯」页添加实例、起来就把事件写进实例日志；之后把标了【改这里】的几处换成自己的参数声明、校验与事件处理。
#
# 用法（在仓库根目录）：
#   powershell -NoProfile -File scripts/new_comm_plugin.ps1 -Name LineMes -Display 产线MES [-PluginName linemes] [-Control] [-DryRun]
# 参数：
#   -Name        PascalCase（拼进源文件名与实例结构体名）
#   -Display     目录名（src/12通讯插件/插件/<Display>/）
#   -PluginName  插件名（配置里 plugin 键用：小写字母开头，只含小写字母、数字、下划线），缺省 = -Name 转小写
#   -Control     插件也要发动作（能力加 QUARTZ_COMM_ACCESS_CONTROL；发动作的示范在事件循环里那段注释）
#   -DryRun      只打印要做什么，不写文件
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [Parameter(Mandatory = $true)][string]$Display,
    [string]$PluginName = '',
    [switch]$Control,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot                         # 仓库根（脚本在 scripts/ 下）
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)         # 源文件照仓库惯例：UTF-8 无 BOM
$Today = Get-Date -Format 'yyyyMMdd'                             # 注释里的日期前缀

function Read-Text([string]$Path) { return [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8) }
function Write-Text([string]$Path, [string]$Text) {
    if ($DryRun) { Write-Host "  [DryRun] 写 $Path"; return }
    $dir = Split-Path -Parent $Path
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    [System.IO.File]::WriteAllText($Path, $Text, $Utf8NoBom)
    Write-Host "  写 $Path"
}
function Get-Eol([string]$Text) { if ($Text.Contains("`r`n")) { return "`r`n" } else { return "`n" } }
# 20261020 ZJH 模板里的一处必须恰好出现一次（模板改了、脚本没跟上就当场停，不生成半对的插件）
function Replace-Once([string]$Text, [string]$Old, [string]$New) {
    $n = ([regex]::Matches($Text, [regex]::Escape($Old))).Count
    if ($n -ne 1) { throw "模板 EventLogger.cpp 里「$Old」出现 $n 次——脚本要跟着模板改" }
    return $Text.Replace($Old, $New)
}

# ---- 1) 参数校验 ----
if ($Name -cnotmatch '^[A-Z][A-Za-z0-9]{1,40}$') { throw "-Name 要 PascalCase（大写字母开头，只含字母数字）：$Name" }
# 20261020 ZJH Q15c 评审 A-M9 / B-M11：目录名不许带空格与括号（根 CMake 的 add_subdirectory 没加引号，会拆错）
if ([string]::IsNullOrWhiteSpace($Display) -or $Display -match '[\\/:*?"<>|\s()]') { throw "目录名不能为空、不能带路径字符、空格或括号：$Display" }
if ([string]::IsNullOrWhiteSpace($PluginName)) { $PluginName = $Name.ToLower() }
if ($PluginName -cnotmatch '^[a-z][a-z0-9_]{1,40}$') { throw "插件名要小写字母开头、只含小写字母数字下划线：$PluginName" }
if (@('eventlogger', 'tcptext') -contains $PluginName) { throw "插件名 $PluginName 已被出厂插件用了（宿主重名的后来者拒）" }
if ($PluginName.StartsWith('fake')) { throw "插件名 $PluginName 以 fake 开头：留给用例的假插件" }
$PluginsDir = Join-Path $Root 'src\12通讯插件\插件'
# 20261020 ZJH 仓库里别的通讯插件已经叫这个名字：拒（宿主重名的后来者拒）
foreach ($f in Get-ChildItem -Path $PluginsDir -Recurse -Filter '*.cpp') {
    if ((Read-Text $f.FullName).Contains("kName = ""$PluginName"";")) { throw "插件名 $PluginName 已被 $($f.FullName) 用了" }
}
$SrcFile = Join-Path $PluginsDir '事件记录\EventLogger.cpp'
$NewDir = Join-Path $PluginsDir $Display
if (Test-Path $NewDir) { throw "目录已存在：$NewDir" }
$Target = "quartz_comm_$PluginName"
$NewFile = "$Name.cpp"
# 20261020 ZJH 先核根 CMake 的锚点（评审 A-M9：原来写完源码才核，失败留下半截目录）
$RootCm = Join-Path $Root 'CMakeLists.txt'
$anchor = 'add_subdirectory(src/12通讯插件/插件/TCP文本)'
$rootText = Read-Text $RootCm
$rootLines = [System.Collections.Generic.List[string]]($rootText -split "`r?`n")
$hits = @(for ($i = 0; $i -lt $rootLines.Count; $i++) { if ($rootLines[$i].TrimStart().StartsWith($anchor)) { $i } })
if ($hits.Count -ne 1) { throw "根 CMakeLists.txt：锚点「$anchor」所在的行出现 $($hits.Count) 次——请手工登记 add_subdirectory(src/12通讯插件/插件/$Display)" }
$Access = if ($Control) { '监视 + 控制' } else { '只监视' }
Write-Host "新通讯插件 $Name（插件名 $PluginName，$Access）→ src\12通讯插件\插件\$Display，目标 $Target"

# ---- 2) 源码：复制并改名 ----
$t = Read-Text $SrcFile
$eol = Get-Eol $t
$t = Replace-Once $t 'constexpr const char* kName = "eventlogger";' "constexpr const char* kName = ""$PluginName"";"
$t = Replace-Once $t 'constexpr const char* kVersion = "1.0.0";' 'constexpr const char* kVersion = "0.1.0";'
$t = Replace-Once $t '"事件记录（示例）：每个事件写进实例日志，可选按日写文件"' """$Name：一句话说明写在这里"""
if ($Control) {
    $t = Replace-Once $t 'return QUARTZ_COMM_ACCESS_MONITOR; }' 'return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }'
}
$t = [regex]::Replace($t, '\bLoggerInst\b', "${Name}Inst")   # 实例结构体
# 20261020 ZJH 示例的头注（讲「事件记录」本身）换成新插件的（评审 B-M11）：去掉第一个 #include 之前的注释行
$lines = [System.Collections.Generic.List[string]]($t -split "`r?`n")
while ($lines.Count -gt 0 -and $lines[0].TrimStart().StartsWith('//')) { $lines.RemoveAt(0) }
$head = @(
    "// $Today ZJH 由 scripts/new_comm_plugin.ps1 从出厂示例「事件记录」生成：通讯插件 $Name（插件名 $PluginName，$Access）。",
    "// 标了【改这里】的几处换成自己的参数声明、校验与事件处理；其余（函数表、实例的起停、事件循环的收尾、异常兜底）照抄即可。",
    "// 线程约定、事件与动作的 JSON 见 src/12通讯插件/CommAbi.h 与 docs/SDK-插件.md §10；不链 Qt，JSON 用 CommPluginKit.h"
)
$t = (@($head) + @($lines)) -join $eol
Write-Text (Join-Path $NewDir $NewFile) $t

# ---- 3) CMake ----
$cm = "# $Today ZJH 由 scripts/new_comm_plugin.ps1 生成：通讯插件 $Name（插件名 $PluginName；C 边界，不链 Qt / HALCON；产物落 plugins/comm）$eol" +
      "# 要链系统库就加 LIBS（如 TCP 用 ws2_32）：quartz_add_comm_plugin($Target SOURCES $NewFile LIBS ws2_32)$eol" +
      "quartz_add_comm_plugin($Target SOURCES $NewFile)$eol"
Write-Text (Join-Path $NewDir 'CMakeLists.txt') $cm

# ---- 4) 登记：根 CMakeLists.txt，插在出厂 TCP 文本插件那一行后面（锚点开头就核过了；按整行找、整行后插：不劈开行尾注释） ----
$rootEol = Get-Eol $rootText
$rootLines.Insert($hits[0] + 1, "add_subdirectory(src/12通讯插件/插件/$Display)   # $Today ZJH scripts/new_comm_plugin.ps1 登记：通讯插件 $PluginName")
Write-Text $RootCm ($rootLines -join $rootEol)

Write-Host ''
Write-Host '下一步：'
Write-Host "  1. cmake --preset vs2026 → cmake --build build --config Debug（产物落 build\Debug\plugins\comm\$Target.dll）"
Write-Host "  2. 起 quartz.exe → 设备窗口「通讯」页 →「＋ 添加插件实例」里应有 $PluginName；添加、启动之后实例日志里能看到事件"
Write-Host '  3. 改【改这里】的几处：参数声明（paramSpecs）、校验（validate：每改一项页面就调一次，要快、不碰外部资源）、事件处理（eventLoop）；'
Write-Host '     约定见 src\12通讯插件\CommAbi.h 头注（线程、Shutdown、配置只在调用期间有效）与 docs\SDK-插件.md §10；JSON 用 CommPluginKit.h'
Write-Host '  4. 自己的线程里异常不许跑出去（模板的 eventLoopGuarded 已包好）；stop 要很快返回'
if ($DryRun) { Write-Host '（DryRun：什么都没写）' }
