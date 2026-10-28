# 20260913 ZJH HC1-T5（HC1 设计 §3.4）：大图压测夹具。
# 包一层无头 soak，把 soak 采样行抓出来，在 quartz.exe 自带的六条 soak 判据之外再加两条本切片的判据：
#   ① 池借不到必须为 0——借不到就是采集侧真的丢帧，是「内存不溢出」这条要求的正反面；
#   ② 私有提交要收敛——后半程增长斜率不得超过前半程的 1/4，否则那是泄漏而不是预热。
# 末行打一句机器可读的 BENCH …，便于把三档结果直接抄进 docs/架构基线-HC1.md。
param(
    [Parameter(Mandatory=$true)][string]$Recipe,   # recipes/bench_*.json
    [int]$Minutes = 3,
    [string]$Config = "Debug",
    [int]$BudgetMB = 0                             # >0 时覆盖内存闸门（传给 QUARTZ_MEM_BUDGET_MB）
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
function Leave($code) { Pop-Location; exit $code }

$exe = Join-Path $root "build\$Config\quartz.exe"
if (-not (Test-Path $exe)) { Write-Host "NO EXE: $exe"; Leave 2 }
if (-not (Test-Path $Recipe)) { Write-Host "NO RECIPE: $Recipe"; Leave 2 }
if ($BudgetMB -gt 0) { $env:QUARTZ_MEM_BUDGET_MB = "$BudgetMB" }

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$output = & $exe --headless --solution $Recipe --soak $Minutes
$soakExit = $LASTEXITCODE
$sw.Stop()
$output | ForEach-Object { Write-Host $_ }

# soak 行形如：
# soak t=10 frames=N fps=F lost=L pool=used/peak/failed spsc=S q=depth/peak/dropped expired=E maxAgeMs=A rssMB=R privMB=P wdAlarms=W（20261021 ZJH HC13-P4：加了 spsc 列，下面的正则用 .* 跨过它）
$soak = @($output | Where-Object { $_ -match '^soak t=' })
if ($soak.Count -eq 0) { Write-Host "NO SOAK LINES"; Leave 3 }

$last = $soak[-1]
if (-not ($last -match 'frames=(\d+).*pool=\d+/(\d+)/(\d+).*q=\d+/(\d+)/(\d+).*rssMB=(\d+).*privMB=(\d+)')) {
    Write-Host "SOAK LINE UNPARSEABLE: $last"
    Leave 3
}
$frames = [int64]$Matches[1]
$poolPeak = [int]$Matches[2]
$poolFailed = [int64]$Matches[3]
$qPeak = [int]$Matches[4]
$qDropped = [int64]$Matches[5]
$rssMB = [int]$Matches[6]
$privMB = [int]$Matches[7]

# 20260913 ZJH 工位行里的分位数也抄出来：基线报告要的是 p99 与 max，不是 avg
$stationLines = @($output | Where-Object { $_ -match '^station .* runs=' })
$p99List = @()
$maxList = @()
foreach ($s in $stationLines) {
    if ($s -match 'p99Ms=([0-9.]+)') { $p99List += [double]$Matches[1] }
    if ($s -match 'maxMs=([0-9.]+)') { $maxList += [double]$Matches[1] }
}
$p99Worst = 0.0
if ($p99List.Count -gt 0) { $p99Worst = ($p99List | Measure-Object -Maximum).Maximum }
$maxWorst = 0.0
if ($maxList.Count -gt 0) { $maxWorst = ($maxList | Measure-Object -Maximum).Maximum }

$verdict = "PASS"
$why = @()

# 判据①：池借不到 = 采集侧真丢帧
if ($poolFailed -gt 0) { $verdict = "FAIL"; $why += "poolFailed=$poolFailed" }

# 判据②：私有提交收敛。前半程含进程预热（池首次触碰、HALCON 惰性初始化），后半程应当基本持平
$priv = @()
foreach ($s in $soak) { if ($s -match 'privMB=(\d+)') { $priv += [int]$Matches[1] } }
if ($priv.Count -ge 4) {
    $half = [int]($priv.Count / 2)
    $slopeA = ($priv[$half - 1] - $priv[0]) / [double]$half
    $slopeB = ($priv[-1] - $priv[$half]) / [double]($priv.Count - $half)
    Write-Host ("privMB slope: first-half={0:N2} MB/sample  second-half={1:N2} MB/sample" -f $slopeA, $slopeB)
    # 20260913 ZJH 下界 1 MB/采样是噪声底：进程自身的日志缓冲与 Qt 内部缓存会有几百 KB 级的起伏，
    # 不给这个底的话，一个完全稳定的进程也可能因为四舍五入被判成泄漏
    $limit = [Math]::Max(1.0, $slopeA / 4.0)
    if ($slopeB -gt $limit) { $verdict = "FAIL"; $why += ("privSlope={0:N2}>{1:N2}" -f $slopeB, $limit) }
} else {
    Write-Host "privMB slope: 样本不足（$($priv.Count) 条，需 >= 4），本次不判收敛"
}

# quartz.exe 自己的六条 soak 判据由退出码带回来
if ($soakExit -ne 0) { $verdict = "FAIL"; $why += "soakExit=$soakExit" }

Write-Host ("BENCH {0} minutes={1} config={2} frames={3} poolPeak={4} poolFailed={5} qPeak={6} qDropped={7} p99Ms={8} maxMs={9} rssMB={10} privMB={11} wall={12:N0}s verdict={13} {14}" -f `
    (Split-Path -Leaf $Recipe), $Minutes, $Config, $frames, $poolPeak, $poolFailed, $qPeak, $qDropped, $p99Worst, $maxWorst, $rssMB, $privMB, $sw.Elapsed.TotalSeconds, $verdict, ($why -join ","))

if ($verdict -eq "FAIL") { Leave 1 }
Leave 0
