# 20260923 ZJH 节点健康闸门：跑一遍无头，查有没有节点在**持续失败**。
#
# 为什么要有它（这是一次真事故留下的）：09-23 用户的方案里一个景深融合节点配成了单键，
# 整个工位起不来（退出码 4）。而当时那五道闸门——全量构建、1088 条用例、无头 20 帧、
# GUI 干净退出 + 当日 [ERROR] 0 条、实机截图——**一条都没响**。
# 原因是引擎对节点失败写的是 QZ_LOGW（[WARN ]，不是 [ERROR]），而且还被 LogThrottle
# 按 5 秒窗口压成稀疏行。也就是说：一个 100% 失败的节点能一路走过全部闸门。
#
# 两条信号，主辅分明：
#   · **主路 = 无头 stdout 的 per-node 行**（HeadlessRunner.cpp:212
#     `node <工位>/<节点> avgUs=… notOk=…`）。这是**精确计数、不经任何节流**，
#     所以判据用它，不用日志。
#   · 辅证 = 日志里的 [WARN ] [FlowEngine] … node X <状态>: …。它受 5 秒节流影响、
#     且尾部那批"期间略过 N 条"在进程退出时会丢，只能当下界用。
#     两条信号对不上（无头说 notOk=0 而日志有失败 WARN）本身就值得报红，所以也查。
#
# 非破坏：不清日志、不改方案。日志按**运行前的文件长度**取偏移，只看新增的那一段。
#
# 用法:  .\scripts\check_node_health.ps1 [-Solution <方案 json>] [-Frames 20] [-Config Debug]
# 退出码（专号专用）:
#   0 = PASS
#   2 = 工位起不来 / 无头进程非零退出（最严重：一帧都没跑）
#   3 = 有节点 notOk > 0（跑起来了，但某个节点在持续失败）
#   4 = 无头说没事，日志里却有节点失败 WARN（两条信号不一致，别放过）
#   5 = 用法错误（方案文件或 exe 不存在）
#   6 = 无头正常退出，却一行 node 统计都没解析到（20260928 ZJH ④：行格式一变正则就对不上——原来这种情况会落到 PASS，闸门静默失效）
# 20260928 ZJH ④ 条件跳过：node 行尾多了 skipped=N（条件不放行、这一件不适用的件数；停用不算）。
#   skipped 等于帧数 = 这一支在这批图里一次都没走：只打印提示、不判 FAIL（测试图集里可能本来就只有一种件）
# 20260928 ZJH ⑤b：skipped 从此还数「没有可测」（逐个检测的源这一件一个都没找到），提示改说「每件都跳过」、两种原因都点到
param(
    [string]$Solution = "recipes\aa_corner.json",
    [int]$Frames = 20,
    [string]$Config = "Debug"
)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
function Leave([int]$code) { Pop-Location; exit $code }

$exe = Join-Path $root "build\$Config\quartz.exe"
if (-not (Test-Path $exe))      { Write-Host "找不到 exe: $exe"; Leave 5 }
if (-not (Test-Path $Solution)) { Write-Host "找不到方案: $Solution"; Leave 5 }
$abs = (Resolve-Path $Solution).Path
$log = Join-Path $root "build\$Config\logs\quartz.log"

# 20260923 ZJH 记下运行**前**的日志长度，跑完只读新增那一段。
# 为什么不清空日志：那是破坏性的，会丢掉现场排查要用的历史。
# 为什么不按时间戳过滤：日志是 Append 打开的，一个文件里混着多次运行，
# 而同一秒内可能有两次运行的行交错——按字节偏移是唯一不会错的锚
$offset = 0
if (Test-Path $log) { $offset = (Get-Item $log).Length }

Write-Host "跑无头: $abs ($Frames 帧)"
# 20260930 ZJH 捕获 exe 的输出时 PowerShell 按 [Console]::OutputEncoding 解码。控制台不是 UTF-8（GBK 这类双字节代码页）时，
# 中文节点名的 UTF-8 字节会把后面的空格吞进一个双字节字里，「 avgUs=」前的空格没了、逐节点行正则对不上——
# 09-30 实测：经 Python 子进程调本脚本，8 行只解析到 4 行，而「一行都没解析到」那道保护抓不到部分漏行，照报 PASS。
# 三道：先把解码改成 UTF-8（没有控制台设不上就算了）；正则容忍空格被吞；以 ASCII 的「node 」行首计数，解析到的比它少就判 FAIL
$prevEnc = $null
try { $prevEnc = [Console]::OutputEncoding; [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }
$out = & $exe --headless --solution $abs --frames $Frames 2>&1
$runExit = $LASTEXITCODE
if ($prevEnc) { try { [Console]::OutputEncoding = $prevEnc } catch { } }

# ---- 主路：无头的 per-node notOk ----
$bad = @()          # 失败的节点
$never = @()        # 20260928 ZJH ④：每件都不适用的节点（这一支在这批图里一次都没走）
$nodeCount = 0
$rawNodeLines = 0   # 20260930 ZJH 以 ASCII 行首「node 」数的行数：解码坏了也数得准，用来兜底
foreach ($line in $out) {
    $s = "$line"
    if ($s.StartsWith('node ')) { $rawNodeLines++ }
    # 20260928 ZJH ④：skipped= 可选（老版本 exe 没有这一段），正则两种都认
    # 20260930 ZJH 节点名后的空格可有可无（被错码吞掉时照样认得出计数）
    if ($s -match '^node (?<st>[^/]+)/(?<node>.+?) ?avgUs=(?<us>\d+) notOk=(?<n>\d+)(?: skipped=(?<sk>\d+))?\s*$') {
        $nodeCount++
        if ([int]$Matches['n'] -gt 0) {
            $bad += [pscustomobject]@{ St = $Matches['st']; Node = $Matches['node']; NotOk = [int]$Matches['n'] }
        }
        if ($Matches['sk'] -and [int]$Matches['sk'] -ge $Frames) {
            $never += ("{0}/{1}" -f $Matches['st'], $Matches['node'])
        }
    }
}

# 工位起不来：这是最严重的一档，连 per-node 行都不会有
$startFailed = @($out | Where-Object { "$_" -match 'start failed' })
if ($runExit -ne 0 -or $startFailed.Count -gt 0) {
    foreach ($l in $startFailed) { Write-Host "  $l" }
    Write-Host "NODEHEALTH nodes=$nodeCount bad=- exit=$runExit verdict=FAIL（工位起不来，一帧都没跑）"
    Leave 2
}

# 20260928 ZJH ④：无头正常退出，却一行 node 统计都没解析到——多半是行格式变了、正则没跟上。
# 原来这种情况一路落到最后的 PASS：闸门自己坏了还报通过，比没有闸门更糟
if ($nodeCount -eq 0) {
    Write-Host "NODEHEALTH nodes=0 bad=? exit=$runExit verdict=FAIL（一行 node 统计都没解析到：无头输出格式与本脚本的正则对不上）"
    Leave 6
}
# 20260930 ZJH 有「node 」行没解析出来：解码或行格式与正则对不上——漏掉的那几行里可能正有失败的节点，不能报通过
if ($nodeCount -lt $rawNodeLines) {
    Write-Host "NODEHEALTH nodes=$nodeCount/$rawNodeLines bad=? exit=$runExit verdict=FAIL（有 node 行没解析出来：输出解码或行格式与本脚本的正则对不上）"
    Leave 6
}
foreach ($n in $never) { Write-Host "  提示：$n 这批图每件都跳过（条件一次都没放行，或逐个检测的源一个都没找到）——确认条件与模板对得上，或这批图里本来就没有这一种件" }

# ---- 辅证：日志里本次运行新增的那一段 ----
$warnNodes = @()
if (Test-Path $log) {
    $len = (Get-Item $log).Length
    if ($len -lt $offset) { $offset = 0 }   # 轮转过：退回整文件扫，宁可多报也别漏
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try {
        $fs.Seek($offset, 'Begin') | Out-Null
        $sr = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::UTF8)
        $tail = $sr.ReadToEnd()
    } finally { $fs.Close() }
    foreach ($line in ($tail -split "`r?`n")) {
        if ($line -match '\[WARN \] \[FlowEngine\].* node (?<node>.+?) (?<status>NotFound|BadInput|ConfigError|Failed|Timeout|Skipped): ') {
            if ($warnNodes -notcontains $Matches['node']) { $warnNodes += $Matches['node'] }
        }
    }
}

if ($bad.Count -gt 0) {
    foreach ($b in $bad) { Write-Host ("  节点持续失败: {0}/{1} notOk={2}/{3}" -f $b.St, $b.Node, $b.NotOk, $Frames) }
    $names = ($bad | ForEach-Object { $_.Node }) -join ","
    Write-Host "NODEHEALTH nodes=$nodeCount bad=$names exit=$runExit verdict=FAIL"
    Leave 3
}

# 20260923 ZJH 无头说没事、日志却报了失败：两条信号对不上。
# 可能是某条路径绕过了 per-node 统计，也可能是我这条正则该修了——
# 无论哪种，"闸门自己内部矛盾"都不该被当成通过
if ($warnNodes.Count -gt 0) {
    Write-Host ("  无头统计 notOk 全 0，但日志里这些节点报了失败: {0}" -f ($warnNodes -join ","))
    Write-Host "NODEHEALTH nodes=$nodeCount bad=? exit=$runExit verdict=FAIL（两条信号不一致）"
    Leave 4
}

Write-Host "NODEHEALTH nodes=$nodeCount bad=none exit=$runExit verdict=PASS"
Leave 0
