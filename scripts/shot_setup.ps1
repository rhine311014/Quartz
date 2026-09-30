# 20260922 ZJH Setup-mode screenshot harness (window convergence work).
#
# Why this exists: the setup-mode layout lives entirely in QWidget land, and the test process
# only has a QCoreApplication -- constructing widgets aborts on the spot. So layout defects
# (wrong cell, invisible panel, canvas clipped) are invisible to every existing gate.
# Step 1 of the window convergence shipped with the flow canvas clipped on the right; only
# a real screenshot caught it.
#
# Two deliberate choices, both learned the hard way:
#   * PrintWindow(PW_RENDERFULLCONTENT) instead of CopyFromScreen -- the target need NOT be
#     foregrounded. No focus stealing while the user works, and an overlapping window cannot
#     corrupt the capture. The first version used CopyFromScreen and captured the editor
#     sitting on top of Quartz instead.
#   * Setup mode is entered by PRE-WRITING the startup registry keys, not by sending clicks.
#     Synthetic keystrokes get eaten by the Chinese IME (a documented trap in this project).
#     Both keys are restored unconditionally at the end -- they are the user's own settings.
#
# ASCII only on purpose: PowerShell 5.1 reads a BOM-less .ps1 as ANSI, and Chinese comments
# make the parser fail with an unrelated-looking syntax error.
#
# Usage:  .\scripts\shot_setup.ps1 [-Out <png path>] [-Seconds <startup wait>]
param(
    [string]$Out = ".tmp_test\setup.png",
    [int]$Seconds = 16,
    # 20260925 ZJH Start as the plain operator (no QUARTZ_DEV_LOGIN). Used to verify A2: with the
    # "last mode = setup" key pre-written, an operator start must land in run mode.
    [switch]$AsOperator,
    # 20260925 ZJH "dark" / "light" to shoot a given theme; empty keeps whatever the user has.
    [string]$Theme = "",
    # 20260925 ZJH Production mode with stations running (autoStart=true forces run mode and starts
    # the stations), started as the plain operator. Used to see the check-item table on a live line.
    [switch]$Production,
    # 20260925 ZJH Shoot the top-level window whose title contains this text instead of the largest
    # one -- e.g. the node setup window opened by QUARTZ_DEV_OPEN_NODE (set that env var yourself
    # before calling; Debug builds only). Empty = the largest window (the main window).
    [string]$Window = "",
    # 20260925 ZJH Run a given solution file (passed as --solution <absolute path>) instead of the
    # user's last one. Used with throwaway probe solutions kept under .tmp_test (e.g. one with a
    # comm channel pointed at a dead port, to see the link chip and the disconnect alarm).
    [string]$Solution = ""
)
$ErrorActionPreference = "Continue"
$base = "HKCU:\Software\Quartz\Quartz"

$oldMode = $null; $oldAuto = $null; $oldTheme = $null
if (Test-Path "$base\app") { $oldMode = (Get-ItemProperty "$base\app" -Name "mode" -ErrorAction SilentlyContinue).mode }
if (Test-Path "$base\run") { $oldAuto = (Get-ItemProperty "$base\run" -Name "autoStart" -ErrorAction SilentlyContinue).autoStart }
if (Test-Path "$base\ui") { $oldTheme = (Get-ItemProperty "$base\ui" -Name "theme" -ErrorAction SilentlyContinue).theme }
"BACKUP mode=$oldMode autoStart=$oldAuto theme=$oldTheme"
if ($Production) { $AsOperator = $true }

# 20260930 ZJH Never "New-Item -Force" on a registry key: on an EXISTING key it wipes every value and
# subkey under it -- that would erase the user's own Quartz settings under app / run / ui. Without
# -Force a missing parent is an error, so walk from the root down and create only the levels that
# are missing.
function Ensure-RegKey([string]$Path) {
    $parts = $Path -split '\\'
    $cur = $parts[0]
    for ($i = 1; $i -lt $parts.Count; $i++) {
        $cur = "$cur\$($parts[$i])"
        if (-not (Test-Path $cur)) { New-Item -Path $cur | Out-Null }
    }
}
Ensure-RegKey "$base\app"
Ensure-RegKey "$base\run"
Set-ItemProperty "$base\app" -Name "mode" -Value "setup"
Set-ItemProperty "$base\run" -Name "autoStart" -Value $(if ($Production) { "true" } else { "false" })
if ($Theme) { Ensure-RegKey "$base\ui"; Set-ItemProperty "$base\ui" -Name "theme" -Value $Theme }

$sig = @'
using System;using System.Runtime.InteropServices;using System.Collections.Generic;
using System.Text;using System.Drawing;using System.Drawing.Imaging;
public class S {
    [DllImport("user32.dll")] public static extern bool EnumWindows(P cb, IntPtr p);
    [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rt,B; }
    public delegate bool P(IntPtr h, IntPtr p);
    static List<IntPtr> g; static int g_pid;
    public static List<IntPtr> Tops(int pid){ g=new List<IntPtr>(); g_pid=pid; EnumWindows(new P(Cb), IntPtr.Zero); return g; }
    static bool Cb(IntPtr h, IntPtr p){ int pid; GetWindowThreadProcessId(h, out pid); if(pid==g_pid && IsWindowVisible(h)) g.Add(h); return true; }
    public static void Close(IntPtr h){ PostMessageW(h, 0x0010, IntPtr.Zero, IntPtr.Zero); }
    public static string Title(IntPtr h){ var sb=new StringBuilder(256); GetWindowTextW(h, sb, 256); return sb.ToString(); }
    public static int[] Size(IntPtr h){ R r; GetWindowRect(h, out r); return new int[]{ r.Rt-r.L, r.B-r.T }; }
    public static string Shot(IntPtr h, string path){
        R r; GetWindowRect(h, out r);
        int w=r.Rt-r.L, ht=r.B-r.T;
        if(w<=0||ht<=0) return "bad rect";
        using(var bmp=new Bitmap(w,ht,PixelFormat.Format32bppArgb)){
            using(var g2=Graphics.FromImage(bmp)){
                IntPtr hdc=g2.GetHdc();
                bool ok=PrintWindow(h, hdc, 2);      // 2 = PW_RENDERFULLCONTENT
                g2.ReleaseHdc(hdc);
                if(!ok) return "PrintWindow failed";
            }
            bmp.Save(path, ImageFormat.Png);
        }
        return w + "x" + ht;
    }
}
'@
Add-Type -TypeDefinition $sig -ReferencedAssemblies System.Drawing -ErrorAction SilentlyContinue | Out-Null
[S]::SetProcessDPIAware() | Out-Null

$dir = Split-Path -Parent $Out
if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory $dir -Force | Out-Null }

# 20260925 ZJH Guard the user's recipes. A screenshot run must never persist anything into them:
# closing Quartz saves a dirty solution, so any bug the run trips over lands in the user's working
# recipe. It happened on 09-25 (opening a multi-template node rewrote its template list; the close
# saved it). Back up every recipe JSON before launch; after exit restore any file the run changed
# and say so loudly -- a RECIPE RESTORED line means the run hit a bug worth chasing.
$recDir = ".\build\Debug\recipes"
$recBak = Join-Path ".tmp_test" ("recipes_backup_" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory $recBak -Force | Out-Null
Get-ChildItem $recDir -File -Filter *.json | Copy-Item -Destination $recBak

# 20260925 ZJH Since A2 an operator can no longer start in setup mode (that was a real hole), so the
# pre-written mode key alone lands us in run mode. Debug builds honour QUARTZ_DEV_LOGIN=engineer
# (audited, warning-logged; compiled out of Release). Scoped to this child process only.
if (-not $AsOperator) { $env:QUARTZ_DEV_LOGIN = "engineer" }
if ($Solution) {
  $solAbs = (Resolve-Path $Solution).Path
  $q = Start-Process -FilePath ".\build\Debug\quartz.exe" -WorkingDirectory ".\build\Debug" -ArgumentList @("--solution", "`"$solAbs`"") -PassThru
} else {
  $q = Start-Process -FilePath ".\build\Debug\quartz.exe" -WorkingDirectory ".\build\Debug" -PassThru
}
Remove-Item Env:\QUARTZ_DEV_LOGIN -ErrorAction SilentlyContinue
Start-Sleep -Seconds $Seconds
$q.Refresh()
"PID=$($q.Id) responding=$($q.Responding)"

$tops = @([S]::Tops($q.Id))
"toplevel windows: $($tops.Count)"
$best = $null; $bestArea = 0
foreach ($h in $tops) {
  $s = [S]::Size($h); $area = $s[0] * $s[1]
  "  hwnd=$h  $($s[0])x$($s[1])  title='$([S]::Title($h))'"
  if ($area -gt $bestArea) { $bestArea = $area; $best = $h }   # main window = the largest one
}
if ($Window) {
  $best = $null
  foreach ($h in $tops) { if ([S]::Title($h) -like "*$Window*") { $best = $h; break } }
  if ($null -eq $best) { "no window titled like '*$Window*'" }
}
if ($null -ne $best) { "shot " + [S]::Shot($best, (Join-Path (Get-Location).Path $Out)) + " -> $Out" }

$arr = @([S]::Tops($q.Id)); [array]::Reverse($arr)
foreach ($h in $arr) { [S]::Close($h); Start-Sleep -Milliseconds 800 }
for ($i=0; $i -lt 12; $i++) { Start-Sleep -Seconds 2; $q.Refresh(); if ($q.HasExited) { break }; foreach ($h in [S]::Tops($q.Id)) { [S]::Close($h) } }
if (-not $q.HasExited) { Stop-Process -Id $q.Id -Force; "FORCED" } else { "clean exit=$($q.ExitCode)" }

# 20260925 ZJH Put back any recipe the run changed (see the guard above), then drop the backup.
$nRestored = 0
foreach ($f in Get-ChildItem $recBak -File) {
  $cur = Join-Path $recDir $f.Name
  if (-not (Test-Path $cur) -or (Get-FileHash $cur).Hash -ne (Get-FileHash $f.FullName).Hash) {
    Copy-Item $f.FullName $cur -Force
    "RECIPE RESTORED $($f.Name) -- the run modified it; find out why"
    $nRestored++
  }
}
Remove-Item $recBak -Recurse -Force
"recipes restored: $nRestored"

# Restore unconditionally -- these are the user's own settings, not ours.
if ($null -ne $oldMode) { Set-ItemProperty "$base\app" -Name "mode" -Value $oldMode } else { Remove-ItemProperty "$base\app" -Name "mode" -ErrorAction SilentlyContinue }
if ($null -ne $oldAuto) { Set-ItemProperty "$base\run" -Name "autoStart" -Value $oldAuto } else { Remove-ItemProperty "$base\run" -Name "autoStart" -ErrorAction SilentlyContinue }
if ($Theme) {
    if ($null -ne $oldTheme) { Set-ItemProperty "$base\ui" -Name "theme" -Value $oldTheme } else { Remove-ItemProperty "$base\ui" -Name "theme" -ErrorAction SilentlyContinue }
}
"RESTORED mode=$oldMode autoStart=$oldAuto theme=$oldTheme"
