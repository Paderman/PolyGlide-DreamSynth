# Opens the plugin in Steinberg's editorhost, steps to the next preset, opens a file dialog and the preset menu, and takes pictures.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public struct Rect { public int Left, Top, Right, Bottom; }
public struct Pt { public int X, Y; }
public static class Win {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref Pt p);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out Rect r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, UIntPtr e);
}
'@
[Win]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force pictures | Out-Null
$hostExe = Get-ChildItem -Recurse "$env:WORK/build" -Filter editorhost.exe | Select-Object -First 1
$plugin = "$env:WORK/build/VST3/Release/PolyGlide-DreamSynth.vst3"
$p = Start-Process $hostExe.FullName -ArgumentList "`"$plugin`"" -PassThru
Start-Sleep 8
$p.Refresh()
if ($p.HasExited) { throw "editorhost ended with $($p.ExitCode)" }
$h = $p.MainWindowHandle
if ($h -eq 0) { throw 'no window' }
[Win]::SetForegroundWindow($h) | Out-Null
$size = New-Object Rect; [Win]::GetClientRect($h, [ref]$size) | Out-Null
$o = New-Object Pt; [Win]::ClientToScreen($h, [ref]$o) | Out-Null
$scale = $size.Right / 920
Write-Host "window $($size.Right) x $($size.Bottom) at $($o.X), $($o.Y)"
function MoveTo($x, $y) { [Win]::SetCursorPos($o.X + $x * $scale, $o.Y + $y * $scale) | Out-Null; Start-Sleep -Milliseconds 300 }
function Click($x, $y) { MoveTo $x $y; [Win]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 80; [Win]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep 1 }
function Picture($name) {
  $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
  $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
  $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
  $bmp.Save("$PWD/pictures/$name.png")
}
Picture '1-open'
Click 898 25
Picture '2-next-preset'
Click 152 66
Start-Sleep 3
Picture '4-file-dialog'
[System.Windows.Forms.SendKeys]::SendWait('{ESC}')
Start-Sleep 2
Click 790 25
MoveTo 590 73
MoveTo 592 75
Start-Sleep 1
Picture '3-menu'
$p.Refresh()
if ($p.HasExited) { throw 'crashed' }
$p.Kill()
