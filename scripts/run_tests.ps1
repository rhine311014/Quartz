param(
    [string]$Config = "Debug",
    [string]$Filter = "",
    # 20260903 ZJH 按源文件名过滤（终审 I7、裁定 8）：doctest 的 -tc 拿用例名匹配，而本项目用例名是中文，
    # 控制台的 ANSI 代码页与源文件里的 UTF-8 字面量对不上，中文通配永远匹配不到。-sf 用的是文件名，全是 ASCII，稳
    [string]$SourceFilter = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
function Leave($code) { Pop-Location; exit $code }

& cmake --build --preset ($Config.ToLower()) --target quartz_tests
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAILED"; Leave 2 }

$exe = Join-Path $root "build\$Config\quartz_tests.exe"
$exeArgs = @()
if ($Filter -ne "") { $exeArgs += "-tc=$Filter" }
if ($SourceFilter -ne "") { $exeArgs += "-sf=$SourceFilter" }
$output = & $exe @exeArgs
$output | ForEach-Object { Write-Host $_ }

# doctest summary line: "[doctest] test cases: N | N passed | M failed | K skipped"
$pattern = "test cases:\s+(\d+)\s+\|\s+(\d+)\s+passed\s+\|\s+(\d+)\s+failed"
$line = ($output | Where-Object { $_ -match $pattern } | Select-Object -First 1)
if (-not $line) { Write-Host "NO SUMMARY LINE - tests did not run"; Leave 3 }
$null = ([string]$line) -match $pattern
$total = [int]$Matches[1]; $passed = [int]$Matches[2]; $failed = [int]$Matches[3]
# 20260903 ZJH 零匹配必须算失败（终审 I7）：判据是「跑了多少条」，过滤器写错时 doctest 报 0 条 0 失败、退出码 0，
# 脚本原来照样打 RESULT total=0 就走人——一条没跑却看着像全绿，是最危险的一种绿
if ($total -eq 0) { Write-Host "NO TESTS MATCHED"; Leave 4 }
Write-Host ("RESULT total={0} passed={1} failed={2}" -f $total, $passed, $failed)
Leave $failed
