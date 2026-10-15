# 20260930 ZJH P6i（设计 docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md §1 P6i）：相机 / IO 插件脚手架。
# 20261014 ZJH Q11b-T6（ADR 0023）：加 -Kind Motion——从假运动插件生成运动控制器插件（MotionAbi.h，产物落 plugins/motion）。
# 相机、IO 与运动插件都是 C 边界（CameraAbi.h / IoAbi.h / MotionAbi.h，不链 Qt、不链 HALCON），假相机 / 假 IO / 假运动就是一份能跑的完整实现——
# 本脚本把它复制成新品牌的插件：改类型名、函数前缀、品牌串，剥掉只给用例的条件编译（假相机验 1.0 旧 ABI 的变体；假运动的用例设备与核验变体），
# 写清单（quartz_cam_<名>.json / quartz_io_<名>.json / quartz_motion_<名>.json：品牌 + 厂商运行时目录），登记到根 CMakeLists.txt。
# 生成的插件能加载、能列出模拟设备：相机能取模拟帧、IO 能读写模拟线、运动插件能在设备窗口「运动」页点动 / 停止 / 复位；
# 之后把模拟的部分（相机的 produceOne / 定时器线程 / 枚举那一行；运动插件的设备列表与按时间现算的轴）换成厂商 SDK 的调用。
#
# 用法（在仓库根目录）：
#   powershell -NoProfile -File scripts/new_camera.ps1 -Name Basler -Display 巴斯勒 [-Kind Camera|Io|Motion] [-Brand Basler] [-RuntimeDir "C:\Program Files\Basler\pylon 7\Runtime\x64"] [-DryRun]
# 参数：
#   -Name       插件名（PascalCase，拼进结构体名与函数前缀）
#   -Display    目录名（src/03相机/插件/<Display>/）
#   -Kind       Camera（缺省，产物落 plugins/cameras）、Io（IO / 光源，产物落 plugins/io）或 Motion（运动控制器，产物落 plugins/motion）
#   -Brand      品牌（设备窗口按它分组；同品牌只认先登记的那个插件），缺省同 -Name
#   -RuntimeDir 厂商运行时目录（清单 runtimeDirs：宿主加载前 SetDllDirectory 到这里，见海康 x64 运行时的坑），多个用分号隔开
#   -DryRun     只打印要做什么，不写文件
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [Parameter(Mandatory = $true)][string]$Display,
    [ValidateSet('Camera', 'Io', 'Motion')][string]$Kind = 'Camera',
    [string]$Brand = '',
    [string]$RuntimeDir = '',   # 多个用分号隔开（-File 方式下数组参数传不进来，按串收再拆）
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

# 20260930 ZJH 剥掉某个宏的条件编译块（假相机里验 1.0 兼容用的 QUARTZ_FAKE_ABI_V10）：
# #ifdef X … [#else …] #endif 留 #else 那段；#ifndef X … [#else …] #endif 留前一段。这几段没有嵌套（生成前核过）
function Remove-MacroBlocks([string]$Text, [string]$Macro) {
    $eol = Get-Eol $Text
    $lines = $Text -split "`r?`n"
    $out = New-Object System.Collections.Generic.List[string]
    $state = 'none'   # none / ifdef-drop / ifdef-keep / ifndef-keep / ifndef-drop
    foreach ($l in $lines) {
        $s = $l.Trim()
        if ($state -eq 'none') {
            if ($s -eq "#ifdef $Macro") { $state = 'ifdef-drop'; continue }
            if ($s -eq "#ifndef $Macro") { $state = 'ifndef-keep'; continue }
            $out.Add($l); continue
        }
        if ($s -like '#if*') { throw "宏 $Macro 的条件编译块里有嵌套，脚本不处理——请手工清理" }
        if ($s -eq '#else') { if ($state -eq 'ifdef-drop') { $state = 'ifdef-keep' } else { $state = 'ifndef-drop' }; continue }
        if ($s -like '#endif*') { $state = 'none'; continue }
        if ($state -eq 'ifdef-keep' -or $state -eq 'ifndef-keep') { $out.Add($l) }
    }
    if ($state -ne 'none') { throw "宏 $Macro 的条件编译块没有闭合" }
    return ($out -join $eol)
}

# ---- 1) 参数校验 ----
$RuntimeDirs = @($RuntimeDir -split ';' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })   # 20260930 ZJH 分号隔开的多个目录
if ($Name -notmatch '^[A-Z][A-Za-z0-9]{1,40}$') { throw "插件名要 PascalCase（字母开头，只含字母数字）：$Name" }
if ([string]::IsNullOrWhiteSpace($Display) -or $Display -match '[\\/:*?"<>|]') { throw "目录名不能为空、不能带路径字符：$Display" }
if ([string]::IsNullOrWhiteSpace($Brand)) { $Brand = $Name }
if ($Brand -match '["\\\t]') { throw "品牌不能带引号、反斜杠或制表符：$Brand" }
$Lower = $Name.ToLower()
$LowerFirst = $Name.Substring(0, 1).ToLower() + $Name.Substring(1)   # 函数前缀：fakeOpen → baslerOpen
$PluginsDir = Join-Path $Root 'src\03相机\插件'
$NewDir = Join-Path $PluginsDir $Display
if (Test-Path $NewDir) { throw "目录已存在：$NewDir" }
if ($Kind -eq 'Camera') {
    $SrcFile = Join-Path $PluginsDir '假相机\FakeCamera.cpp'; $Struct = 'FakeCam'; $NewStruct = "${Name}Cam"
    $Target = "quartz_cam_$Lower"; $NewFile = "${Name}Camera.cpp"; $OutDir = ''
} elseif ($Kind -eq 'Io') {
    $SrcFile = Join-Path $PluginsDir '假IO\FakeIo.cpp'; $Struct = 'FakeIo'; $NewStruct = "${Name}Io"
    $Target = "quartz_io_$Lower"; $NewFile = "${Name}Io.cpp"; $OutDir = ' OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/io"'
} else {
    # 20261014 ZJH Q11b-T6 运动控制器：从假运动插件生成（设备 sim / sim8、按时间现算的轴）
    $SrcFile = Join-Path $PluginsDir '假运动\FakeMotion.cpp'; $Struct = 'FakeMotion'; $NewStruct = "${Name}Motion"
    $Target = "quartz_motion_$Lower"; $NewFile = "${Name}Motion.cpp"; $OutDir = ' OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/motion"'
}
Write-Host "新${Kind}插件 $Name（品牌 $Brand）→ src\03相机\插件\$Display，目标 $Target"

# ---- 2) 源码：复制并改名 ----
$t = Read-Text $SrcFile
$t = Remove-MacroBlocks $t 'QUARTZ_FAKE_ABI_V10'
if ($Kind -eq 'Motion') {
    # 20261014 ZJH Q11b 评审：假运动插件里只给用例的宏块（用例设备 broken、没有中止 / 没有复位的核验变体）不进骨架
    foreach ($m in @('QUARTZ_FAKE_MOTION_TEST_DEVICES', 'QUARTZ_FAKE_MOTION_NO_HALT', 'QUARTZ_FAKE_MOTION_NO_RESET', 'QUARTZ_FAKE_MOTION_SHORT_TABLE')) { $t = Remove-MacroBlocks $t $m }
}
$t = $t.Replace('QUARTZ_FAKE_IO_VERSION', "QUARTZ_$($Name.ToUpper())_IO_VERSION")
$t = $t.Replace('QUARTZ_FAKE_MOTION_VERSION', "QUARTZ_$($Name.ToUpper())_MOTION_VERSION")   # 20261014 ZJH Q11b-T6 运动插件的版本宏
# 枚举那一行先整段换（C 串里的 \t 与后面的型号名之间没有词边界，下面按词换结构体名换不到它）
$t = $t.Replace('"FAKE-0001\tFakeCam\tFake\n"', """$($Name.ToUpper())-0001\t${Name}Cam\t$Brand\n""")
$t = [regex]::Replace($t, "\b$Struct\b", $NewStruct)                           # 结构体
$t = [regex]::Replace($t, '\bfake([A-Z]\w*)', "$LowerFirst`$1")                # 函数前缀
$t = $t.Replace('return "Fake";', "return ""$Brand"";").Replace('fake IO', "$Brand IO").Replace('fake motion', "$Brand motion").Replace('"FAKE-0001"', """$($Name.ToUpper())-0001""")   # 读序列号那一处也换
$eol = Get-Eol $t
# 20261014 ZJH Q11b-T6 运动插件要换掉的模拟部分不一样（设备列表、按时间现算的轴、软限位故障）
if ($Kind -eq 'Motion') { $Hint = '设备列表、按时间现算的轴位置 / 到位 / 软限位故障' } else { $Hint = '枚举那一行、产帧 / 定时器线程' }
$t = "// $Today ZJH 由 scripts/new_camera.ps1 从假${Kind}插件生成（$Brand）：模拟的部分（$Hint）换成厂商 SDK 的调用$eol" + $t
Write-Text (Join-Path $NewDir $NewFile) $t

# ---- 3) CMake 与清单 ----
$json = '{ "brand": "' + $Brand + '", "runtimeDirs": [' + (($RuntimeDirs | ForEach-Object { '"' + ($_ -replace '\\', '/') + '"' }) -join ', ') + '] }'
$cm = "# $Today ZJH 由 scripts/new_camera.ps1 生成：$Brand ${Kind} 插件（C 边界，不链 Qt / HALCON）$eol" +
      "quartz_add_camera_plugin($Target SOURCES $NewFile$OutDir)$eol" +
      "# 清单与 DLL 同名同目录：宿主靠它取品牌与厂商运行时目录（加载前 SetDllDirectory 到 runtimeDirs）$eol" +
      "add_custom_command(TARGET $Target POST_BUILD$eol" +
      "    COMMAND `${CMAKE_COMMAND} -E copy_if_different$eol" +
      "        ""`${CMAKE_CURRENT_SOURCE_DIR}/$Target.json""$eol" +
      "        ""`$<TARGET_FILE_DIR:$Target>/$Target.json"")$eol"
Write-Text (Join-Path $NewDir 'CMakeLists.txt') $cm
Write-Text (Join-Path $NewDir "$Target.json") $json

# ---- 4) 登记：根 CMakeLists.txt，插在海康插件那一行后面 ----
$p = Join-Path $Root 'CMakeLists.txt'; $t = Read-Text $p; $eol = Get-Eol $t
$anchor = "add_subdirectory(src/03相机/插件/海康)"
$n = ([regex]::Matches($t, [regex]::Escape($anchor))).Count
if ($n -ne 1) { throw "根 CMakeLists.txt：锚点出现 $n 次——请手工登记 add_subdirectory(src/03相机/插件/$Display)" }
$t = $t.Replace($anchor, $anchor + $eol + "add_subdirectory(src/03相机/插件/$Display)   # $Today ZJH scripts/new_camera.ps1 登记：$Brand")
Write-Text $p $t

Write-Host ''
Write-Host '下一步：'
Write-Host '  1. cmake --preset vs2026 → cmake --build build --config Debug（产物与清单落 build\Debug\plugins\cameras、plugins\io 或 plugins\motion）'
if ($Kind -eq 'Motion') {
    # 20261014 ZJH Q11b-T6 运动插件：方案里配上设备，在设备窗口「运动」页走一遍
    Write-Host ('  2. 方案 motion.devices 加一台 {"brand": "' + $Brand + '", "device": "sim"}，设备窗口「运动」页应能看到 4 根轴、能点动 / 停止 / 复位')
    Write-Host '  3. 把设备列表 / 打开 / 下发 / 读位置 / 状态 / 中止 / 复位换成厂商 SDK；约定见 src\03相机\MotionAbi.h 头注（moveAbs 返回前清到位、全收或全拒、线程安全）与 docs\SDK-插件.md §9'
} else {
    Write-Host '  2. 设备窗口里应能枚举出一台模拟设备（品牌 ' + $Brand + '），开流能出模拟帧'
    Write-Host '  3. 把枚举 / 打开 / 取流 / 参数读写换成厂商 SDK；约定见 src\03相机\CameraAbi.h（或 IoAbi.h）与 docs\SDK-插件.md 的「相机插件」一节'
}
Write-Host '  4. 厂商 SDK 的坑先查 CLAUDE.md 的「海康 MVS 已知陷阱」：DLL 枚举后别 FreeLibrary、上电默认触发模式、定长字符数组不保证 \0、x64 运行时目录置前'
if ($DryRun) { Write-Host '（DryRun：什么都没写）' }
