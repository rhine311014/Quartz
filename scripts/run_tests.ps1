param(
    [string]$Config = "Debug",
    [string]$Filter = ""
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
$output = & $exe @exeArgs
$output | ForEach-Object { Write-Host $_ }

# doctest summary line: "[doctest] test cases: N | N passed | M failed | K skipped"
$pattern = "test cases:\s+(\d+)\s+\|\s+(\d+)\s+passed\s+\|\s+(\d+)\s+failed"
$line = ($output | Where-Object { $_ -match $pattern } | Select-Object -First 1)
if (-not $line) { Write-Host "NO SUMMARY LINE - tests did not run"; Leave 3 }
$null = ([string]$line) -match $pattern
$total = [int]$Matches[1]; $passed = [int]$Matches[2]; $failed = [int]$Matches[3]
Write-Host ("RESULT total={0} passed={1} failed={2}" -f $total, $passed, $failed)
Leave $failed
