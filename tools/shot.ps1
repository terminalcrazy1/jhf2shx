param([string]$Exe, [string]$Arg, [string]$Out, [int]$WaitMs = 1500)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class WCap {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
$argList = if ($Arg -match '\s') { '"' + $Arg + '"' } else { $Arg }
$p = if ($argList) { Start-Process $Exe -ArgumentList $argList -PassThru } else { Start-Process $Exe -PassThru }
$hwnd = [IntPtr]::Zero
for ($i = 0; $i -lt 30 -and $hwnd -eq [IntPtr]::Zero; $i++) {
  Start-Sleep -Milliseconds 100
  $p.Refresh()
  $hwnd = $p.MainWindowHandle
}
Start-Sleep -Milliseconds $WaitMs
$p.Refresh()
if ($p.MainWindowHandle -ne [IntPtr]::Zero) { $hwnd = $p.MainWindowHandle }
if ($hwnd -eq [IntPtr]::Zero) { "no window; exited=$($p.HasExited)"; if (-not $p.HasExited) { $p.Kill() }; exit 1 }
$r = New-Object WCap+RECT
[void][WCap]::GetWindowRect($hwnd, [ref]$r)
$w = $r.R - $r.L; $h = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap($w, $h)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
[void][WCap]::PrintWindow($hwnd, $hdc, 2)
$g.ReleaseHdc($hdc); $g.Dispose()
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
"captured $w x $h -> $Out; alive=$(-not $p.HasExited)"
if (-not $p.HasExited) { $p.Kill() }
