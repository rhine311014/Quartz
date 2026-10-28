# 20261021 ZJH HC13-P4（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R4-3）：工控机长跑夹具。
# 包一层无头 soak（quartz.exe --headless --solution <方案> --soak <分钟>），实时把每 10 s 一行的 soak 采样写进日志文件（边跑边看），
# 跑完把六条判据与结论打出来、退出码照传（0 = 通过，7 = 判据不过，其他 = 起不来 / 装不上）。
# 用法（工控机上，真相机、真方案）：
#   powershell -ExecutionPolicy Bypass -File scripts\run_soak.ps1 -Recipe recipes\现场方案.json -Hours 24
#   powershell -ExecutionPolicy Bypass -File scripts\run_soak.ps1 -Recipe recipes\现场方案.json -Minutes 2      # 先跑两分钟冒烟
# 看哪几列、什么算过、出问题收哪些文件：docs/长跑-HC13.md
param(
    [Parameter(Mandatory=$true)][string]$Recipe,   # 方案 / 配方文件（与产线用的同一份）
    [int]$Hours = 0,                               # 跑几小时（与 -Minutes 二选一；都没给 = 24 小时）
    [int]$Minutes = 0,                             # 跑几分钟（冒烟用）
    [string]$Exe = "",                             # quartz.exe 路径（空 = 依次找 build\Release、build\Debug、脚本上一级目录）
    [string]$Root = "",                            # 程序根目录（传给 --root：config / logs / recipes\flows / 插件的父目录；空 = quartz.exe 所在目录）
    [string]$Out = ""                              # 日志目录（空 = <仓库或程序目录>\soak_logs）
)
$ErrorActionPreference = "Stop"
# 20261022 ZJH 脚本上一级目录（仓库根或部署目录）。注意 PowerShell 变量名不分大小写：这里原来叫 $root，与参数 -Root 是同一个变量，
# 不给 -Root 时被这一行改成仓库根、再当 --root 传下去，插件一个都找不到（HC13 冒烟实发）
$baseDir = Split-Path -Parent $PSScriptRoot

# 20261021 ZJH 找程序：显式给的优先；其次 Release（现场跑的）、Debug（开发机）、与脚本同级的部署目录。路径一律按字面（方括号之类不当通配符）
if ($Exe -eq "") {
    foreach ($cand in @((Join-Path $baseDir "build\Release\quartz.exe"), (Join-Path $baseDir "build\Debug\quartz.exe"), (Join-Path $baseDir "quartz.exe"))) {
        if (Test-Path -LiteralPath $cand) { $Exe = $cand; break }
    }
}
if ($Exe -eq "" -or -not (Test-Path -LiteralPath $Exe)) { Write-Host "找不到 quartz.exe（用 -Exe 指定）"; exit 2 }
if (-not (Test-Path -LiteralPath $Recipe)) { Write-Host "找不到方案：$Recipe"; exit 2 }
if ($Root -ne "" -and -not (Test-Path -LiteralPath $Root)) { Write-Host "找不到程序根目录：$Root"; exit 2 }

# 20261021 ZJH 时长：分钟优先（冒烟），其次小时，都没给按 24 小时
$total = 0
if ($Minutes -gt 0) { $total = $Minutes } elseif ($Hours -gt 0) { $total = $Hours * 60 } else { $total = 24 * 60 }

if ($Out -eq "") { $Out = Join-Path $baseDir "soak_logs" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$log = Join-Path $Out "soak_$stamp.log"

# 20261021 ZJH 命令行参数：--root 只在给了时带
$argList = @("--headless", "--solution", $Recipe, "--soak", "$total")
if ($Root -ne "") { $argList += @("--root", $Root) }

Write-Host "长跑开始：$total 分钟，方案 $Recipe，程序 $Exe"
Write-Host "日志：$log（每 10 s 一行 soak 采样，可以另开一个窗口 Get-Content -Wait -Encoding UTF8 盯着看）"
$sw = [System.Diagnostics.Stopwatch]::StartNew()
# 20261021 ZJH quartz.exe 按 UTF-8 输出：控制台编码不改的话 5.1 按系统代码页（GBK）解，中文判据行全成乱码、匹配不上。跑完还原
$oldEncoding = [Console]::OutputEncoding
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
# 20261021 ZJH 边跑边逐行追加进日志（不把 24 小时的输出攒在内存里），soak 采样行同时打到控制台。
# 不用 2>&1：5.1 会把原生程序的标准错误包成错误记录，「Stop」之下第一行就把脚本掐了（quartz 的日志在 logs\ 里，标准输出够用）
$ErrorActionPreference = "Continue"
try {
    & $Exe @argList | ForEach-Object {
        Add-Content -LiteralPath $log -Value $_ -Encoding UTF8
        if ($_ -match '^soak t=') { Write-Host $_ }
    }
    $code = $LASTEXITCODE
} finally {
    [Console]::OutputEncoding = $oldEncoding   # 20261021 ZJH 还原控制台编码（中途 Ctrl+C 也还原）
    $ErrorActionPreference = "Stop"
}
$sw.Stop()

# 20261021 ZJH 结论：六条判据行（① … ⑥）、result= 行、最后一条 soak 采样
$lines = @()
if (Test-Path -LiteralPath $log) { $lines = Get-Content -LiteralPath $log -Encoding UTF8 }
$verdictLines = @($lines | Where-Object { $_ -match '^[①②③④⑤⑥]' -or $_ -match '^result=' -or $_ -match '^watchdogAlarms=' -or $_ -match '^log dropped=' })
$soakLines = @($lines | Where-Object { $_ -match '^soak t=' })
Write-Host ""
# 20261021 ZJH 不到一小时按分钟报（冒烟时原来显示「0.0 小时」）
if ($sw.Elapsed.TotalHours -lt 1) { Write-Host ("跑了 {0:N1} 分钟，soak 采样 {1} 行" -f ($sw.Elapsed.TotalMinutes), $soakLines.Count) }
else { Write-Host ("跑了 {0:N1} 小时，soak 采样 {1} 行" -f ($sw.Elapsed.TotalHours), $soakLines.Count) }
if ($soakLines.Count -gt 0) { Write-Host ("最后一行：" + $soakLines[-1]) }
$verdictLines | ForEach-Object { Write-Host $_ }
if ($code -eq 0) { Write-Host "SOAK PASS" } elseif ($code -eq 7) { Write-Host "SOAK FAIL（见上面打 ✗ 的判据）" } else { Write-Host "SOAK ERROR（退出码 $code，见日志开头）" }
exit $code
