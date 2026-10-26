# 20260930 ZJH P6i（设计 docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md §1 P6i）：新检测算子脚手架。
# 从 src/06检测工具/00模板 复制一套（XxxTool / XxxParams / Plugin.cpp / CMakeLists.txt）、从 src/tests/TestTemplatePlugin.cpp 复制一份用例，
# 改好名字后登记到六处：检测工具 CMake、测试插件依赖、测试源文件、工具目录（ToolCatalog）、逐个检测分类表（InstanceRegions）、算子总数（TestFieldDecl）。
# 生成的算子行为与模板算子相同（能加载、能跑、load(save()) 恒等），用例一上来就是绿的；之后把算法写进 run()、参数写进 Params，用例改成验算法。
#
# 用法（在仓库根目录）：
#   powershell -NoProfile -File scripts/new_tool.ps1 -Name EdgeCount -Display 数边 -Hint "数一数边缘有几条" -Category Measure `
#       -Purpose Dimension,Defect -Aliases 边,计数 [-PerInstance Eligible] [-DryRun]
# 参数：
#   -Name        类型名（PascalCase，进方案文件与主从参数签名，定了就别改）
#   -Display     中文显示名（工具箱、节点缺省名）
#   -Hint        工具目录里「什么时候选它」的一句话
#   -Category    工具箱类别：Acquire / Match / Locate / Measure / Inspect / Code / Judge / Logic / Comm / Ai（Inspect 在工具箱里归 Measure，插件自报「检测」；Ai 是 A1 加的 AI 类）
#   -Purpose     按目的选工具的标签（ToolPurpose）：Presence / Position / Dimension / Defect / Color / Code / Text / Logic / Output，多个用逗号或空格隔开
#   -Aliases     搜索别名，多个用逗号或空格隔开
#   -PerInstance 逐个检测时怎么对待：Eligible（能逐个跑，测量 / 定位 / 图像处理）/ Consumer（在外面用区的结果：汇总、分流、输出）/ Cannot（要多张图或单一参考）
#   -DryRun      只打印要做什么，不写文件
# 做完后：cmake --preset vs2026 → cmake --build build --config Debug → build\Debug\quartz_tests.exe -sf="*Test<Name>*"
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [Parameter(Mandatory = $true)][string]$Display,
    [Parameter(Mandatory = $true)][string]$Hint,
    [ValidateSet('Acquire', 'Match', 'Locate', 'Measure', 'Inspect', 'Code', 'Judge', 'Logic', 'Comm', 'Ai')][string]$Category = 'Measure',
    [string]$Purpose = 'Dimension',   # 逗号分隔（-File 方式下数组参数传不进来，一律按串收再拆）
    [string]$Aliases = '',            # 逗号分隔（中文逗号也认）
    [ValidateSet('Eligible', 'Consumer', 'Cannot')][string]$PerInstance = 'Eligible',
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot                         # 仓库根（脚本在 scripts/ 下）
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)         # 源文件照仓库惯例：UTF-8 无 BOM
$Today = Get-Date -Format 'yyyyMMdd'                             # 注释里的日期前缀

# 20260930 ZJH 读 / 写文本：统一 UTF-8；DryRun 只报不写
function Read-Text([string]$Path) { return [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8) }
function Write-Text([string]$Path, [string]$Text) {
    if ($DryRun) { Write-Host "  [DryRun] 写 $Path"; return }
    $dir = Split-Path -Parent $Path
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    [System.IO.File]::WriteAllText($Path, $Text, $Utf8NoBom)
    Write-Host "  写 $Path"
}
# 20260930 ZJH 在文本里把「锚点」恰好一处替换掉；锚点不是恰好一处就停（别在认不出的文件上乱改）
function Replace-Once([string]$Text, [string]$Anchor, [string]$With, [string]$What) {
    $n = ([regex]::Matches($Text, [regex]::Escape($Anchor))).Count
    if ($n -ne 1) { throw "$What：锚点出现 $n 次（要恰好 1 次），文件可能已被改过——请手工登记：$Anchor" }
    return $Text.Replace($Anchor, $With)
}
# 20260930 ZJH 仓库源文件是 CRLF 还是 LF：插入的行跟着它走，免得一个文件里混两种换行
function Get-Eol([string]$Text) { if ($Text.Contains("`r`n")) { return "`r`n" } else { return "`n" } }

# ---- 1) 参数校验 ----
# 20260930 ZJH 目的与别名按逗号拆（中文逗号也认），目的逐个核对是 ToolPurpose 里有的
$PurposeSet = @('Presence', 'Position', 'Dimension', 'Defect', 'Color', 'Code', 'Text', 'Logic', 'Output')
$PurposeList = @($Purpose -split '[,，\s]+' | Where-Object { $_ -ne '' })   # -File 方式下 a,b 会先被拆成数组再用空格拼回：逗号与空白都算分隔
foreach ($x in $PurposeList) { if ($PurposeSet -notcontains $x) { throw "目的只认 $($PurposeSet -join ' / ')：$x" } }
if ($PurposeList.Count -eq 0) { throw '至少给一个目的（-Purpose）' }
$AliasList = @($Aliases -split '[,，\s]+' | Where-Object { $_ -ne '' })
if ($Name -notmatch '^[A-Z][A-Za-z0-9]{1,40}$') { throw "类型名要 PascalCase（字母开头，只含字母数字）：$Name" }
if ([string]::IsNullOrWhiteSpace($Display) -or $Display -match '["\\]') { throw "显示名不能为空、不能带引号或反斜杠：$Display" }
if ($Hint -match '["\\]') { throw "说明不能带引号或反斜杠：$Hint" }
foreach ($a in $AliasList) { if ($a -match '["\\]') { throw "别名不能带引号或反斜杠：$a" } }
$ToolsDir = Join-Path $Root 'src\06检测工具'
$Lower = $Name.ToLower()
$Target = "quartz_tool_$Lower"
# 已有同名类型：各算子头文件里 staticTypeName() 返回的字面量
$dup = Get-ChildItem -Path $ToolsDir -Recurse -Filter '*.h' | Select-String -Pattern ('staticTypeName\(\)\s*\{\s*return QStringLiteral\("' + [regex]::Escape($Name) + '"\)') -List
if ($dup) { throw "类型名 $Name 已被占用：$($dup[0].Path)" }
# 目录序号：现有「NN名字」的最大号 + 1
$maxNo = 0
foreach ($d in Get-ChildItem -Path $ToolsDir -Directory) { if ($d.Name -match '^(\d+)') { $n = [int]$Matches[1]; if ($n -gt $maxNo) { $maxNo = $n } } }
$DirName = ('{0:D2}' -f ($maxNo + 1)) + $Display
$NewDir = Join-Path $ToolsDir $DirName
if (Test-Path $NewDir) { throw "目录已存在：$NewDir" }
# 类别：工具箱枚举与插件自报的中文类别
$CatMap = @{ Acquire = @('Acquire', '采集'); Match = @('Match', '定位'); Locate = @('Locate', '定位'); Measure = @('Measure', '测量');
             Inspect = @('Measure', '检测'); Code = @('Code', '追溯'); Judge = @('Judge', '判定'); Logic = @('Logic', '逻辑'); Comm = @('Comm', '通信');
             Ai = @('Ai', 'AI') }   # 20261027 ZJH A1：AI 类（深度学习与 OCR）
$CatEnum = $CatMap[$Category][0]
$CatZh = $CatMap[$Category][1]

Write-Host "新算子 $Name（$Display）→ $DirName，目标 $Target，工具箱类别 $CatEnum，插件类别「$CatZh」，逐个检测 $PerInstance"

# ---- 2) 插件源码：从 00模板 复制并改名 ----
$TplDir = Join-Path $ToolsDir '00模板'
$fileMap = [ordered]@{ 'CMakeLists.txt' = 'CMakeLists.txt'; 'Plugin.cpp' = 'Plugin.cpp';
                       'TemplateParams.h' = "${Name}Params.h"; 'TemplateParams.cpp' = "${Name}Params.cpp";
                       'TemplateTool.h' = "${Name}Tool.h"; 'TemplateTool.cpp' = "${Name}Tool.cpp" }
foreach ($src in $fileMap.Keys) {
    $t = Read-Text (Join-Path $TplDir $src)
    $t = $t.Replace('TemplateTool', "${Name}Tool").Replace('TemplateParams', "${Name}Params").Replace('quartz_tool_template', $Target)
    if ($src -eq 'TemplateTool.h') {
        $t = Replace-Once $t 'return QStringLiteral("Template"); }' "return QStringLiteral(""$Name""); }" '类型名'
        $t = Replace-Once $t 'return QStringLiteral("模板算子"); }' "return QStringLiteral(""$Display""); }" '显示名'
        $t = Replace-Once $t 'QString category() const override { return QStringLiteral("输出"); }' "QString category() const override { return QStringLiteral(""$CatZh""); }" '类别'
    }
    if ($src -ne 'CMakeLists.txt') {
        $eol = Get-Eol $t
        $t = "// $Today ZJH 由 scripts/new_tool.ps1 从 00模板 生成（$Display / $Name）：算法写进 ${Name}Tool::run()，参数写进 ${Name}Params$eol" + $t
    }
    Write-Text (Join-Path $NewDir $fileMap[$src]) $t
}

# ---- 3) 用例：从 TestTemplatePlugin.cpp 复制并改名 ----
$t = Read-Text (Join-Path $Root 'src\tests\TestTemplatePlugin.cpp')
$t = $t.Replace('loadTemplateTool', "load${Name}Tool").Replace('quartz_tool_template', $Target)
$t = $t.Replace('QStringLiteral("Template")', "QStringLiteral(""$Name"")").Replace('create("Template")', "create(""$Name"")")
$t = $t.Replace('"模板算子"', """$Display""").Replace('pTool->category() == "输出"', "pTool->category() == ""$CatZh""").Replace('TEST_CASE("模板插件: ', "TEST_CASE(""$Name 插件: ")
$eol = Get-Eol $t
$t = "// $Today ZJH 由 scripts/new_tool.ps1 生成（$Display / $Name）：先验模板行为（能加载、能跑、load(save()) 恒等），写了算法后改成验算法$eol" + $t
Write-Text (Join-Path $Root "src\tests\Test$Name.cpp") $t

# ---- 4) 登记 ----
Write-Host '登记：'
# 4a 检测工具 CMake：末尾加一个子目录
$p = Join-Path $ToolsDir 'CMakeLists.txt'; $t = Read-Text $p; $eol = Get-Eol $t
if (-not $t.EndsWith($eol)) { $t += $eol }
$t += "# $Today ZJH $Display（$Name）：scripts/new_tool.ps1 生成$eol" + "add_subdirectory($DirName)$eol"
Write-Text $p $t
# 4b 测试插件依赖：只编 quartz_tests 也要把新插件带上（不然干净克隆上用例找不到 DLL）
$p = Join-Path $Root 'src\tests\plugins\CMakeLists.txt'; $t = Read-Text $p; $eol = Get-Eol $t
if (-not $t.EndsWith($eol)) { $t += $eol }
$t += "# $Today ZJH $Display（$Name）：scripts/new_tool.ps1 登记$eol" + "add_dependencies(quartz_tests $Target)$eol"
Write-Text $p $t
# 4c 测试源文件：插在模板插件用例后面
$p = Join-Path $Root 'src\tests\CMakeLists.txt'; $t = Read-Text $p; $eol = Get-Eol $t
$t = Replace-Once $t "    TestTemplatePlugin.cpp$eol" ("    TestTemplatePlugin.cpp$eol" + "    Test$Name.cpp$eol") '测试源文件'
Write-Text $p $t
# 4d 工具目录：插在模板算子（最后一条、缺省隐藏）前面
$p = Join-Path $Root 'src\09界面\主题\ToolCatalog.cpp'; $t = Read-Text $p; $eol = Get-Eol $t
$tr = { param($s) return 'QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "' + $s + '"))' }
$purposes = ($PurposeList | ForEach-Object { "ToolPurpose::$_" }) -join ', '
$aliasText = ($AliasList | ForEach-Object { & $tr $_ }) -join ', '
$entry = "        // $Today ZJH scripts/new_tool.ps1 登记：$Display（$Name）$eol" +
         "        { QStringLiteral(""$Name""), $(& $tr $Display), ToolCategory::$CatEnum, false,$eol" +
         "          {$purposes}, $(& $tr $Hint), {$aliasText} },$eol"
$anchor = '        // 20260906 ZJH Template 缺省隐藏'
$t = Replace-Once $t $anchor ($entry + $anchor) '工具目录'
Write-Text $p $t
# 4e 逐个检测分类表：插在「不能逐个跑」那一段之后
$p = Join-Path $Root 'src\01视觉内核\InstanceRegions.cpp'; $t = Read-Text $p; $eol = Get-Eol $t
$anchor = "            m.insert(QString::fromLatin1(sz), PerInstanceClass::Cannot);$eol        }$eol"
$t = Replace-Once $t $anchor ($anchor + "        m.insert(QStringLiteral(""$Name""), PerInstanceClass::$PerInstance);   // $Today ZJH scripts/new_tool.ps1 登记：$Display$eol") '逐个检测分类表'
Write-Text $p $t
# 4f 算子总数：加一
$p = Join-Path $Root 'src\tests\TestFieldDecl.cpp'; $t = Read-Text $p
$m = [regex]::Match($t, 'typeNames\(\)\.size\(\) == (\d+)\);')
if (-not $m.Success) { throw '算子总数：没找到 typeNames().size() == N——请手工改 TestFieldDecl.cpp' }
$nOld = [int]$m.Groups[1].Value
$t = $t.Replace($m.Value, "typeNames().size() == $($nOld + 1));   // $Today ZJH scripts/new_tool.ps1 加了 $Name")
Write-Text $p $t

# ---- 5) 下一步 ----
Write-Host ''
Write-Host '下一步：'
Write-Host '  1. cmake --preset vs2026（新子目录要重新配置）→ cmake --build build --config Debug'
Write-Host "  2. build\Debug\quartz_tests.exe -sf=""*Test$Name*""（模板行为，应全绿）；再跑全量（TestFieldDecl / TestToolCatalog / TestInstanceRegions 会查登记）"
Write-Host "  3. 算法写进 src\06检测工具\$DirName\${Name}Tool.cpp 的 run()，参数写进 ${Name}Params.cpp，用例 src\tests\Test$Name.cpp 改成验算法"
Write-Host '  4. 有「引用别的节点」的参数（不是 imageFrom）：在 src\01视觉内核\NodeRefs.cpp 的 nodeRefSlots() 登记（改名跟随、体检、「选…」按钮靠它）'
Write-Host '  5. 国际化：显示串（参数名 / 提示 / 字段名）写中文原文，跑 scripts/i18n.py tools-update 重导 tools_en.ts 再翻；报错句用 QCoreApplication::translate("<文件名>", "…")，跑 scripts/i18n.py update 再翻'
Write-Host '     （译完之前 TestI18n 的「工具目录全是英文」「译文完整」会红——那是提醒你翻，不是脚手架坏了）'
Write-Host '  6. README.md 的检测工具概述、docs/SDK-插件.md 里的约定按需补'
if ($DryRun) { Write-Host '（DryRun：什么都没写）' }
