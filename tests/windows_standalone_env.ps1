# The Windows Standalone app started as a person starts it, in one environment (the caller sets the
# environment variables): it must open its window on the screen, draw it (not a blank or one-colour
# window), keep running, and quit by itself with exit code 0 when its window is closed.
#   pwsh tests/windows_standalone_env.ps1 <SSO-25.exe> <label> <folder for the screenshot>
# With SSO25_KEYBOARD_BUTTON=1 it also opens and closes the on-screen keyboard three times: the window must be as
# wide with it as without, and end as it was.
# Prints one line: RESULT <label> PASS|FAIL <details>. Exit code 1 on FAIL.
param([string]$Exe, [string]$Label, [string]$OutDir)

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class W {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, UIntPtr e);
}
"@

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$fail = @()
$p = Start-Process -FilePath $Exe -PassThru -RedirectStandardError (Join-Path $OutDir "$Label-stderr.txt") -RedirectStandardOutput (Join-Path $OutDir "$Label-stdout.txt")
$h = [IntPtr]::Zero
for ($i = 0; $i -lt 100 -and $h -eq [IntPtr]::Zero; $i++) {
    Start-Sleep -Milliseconds 200
    if ($p.HasExited) { break }
    $p.Refresh(); $h = $p.MainWindowHandle
}
if ($h -eq [IntPtr]::Zero) { $fail += "no window" }
Start-Sleep -Seconds 6
$std = -1; $size = "?"
if (-not $p.HasExited -and $h -ne [IntPtr]::Zero) {
    # the Windows 11 on ARM runner may greet with its Start menu open, over the app
    for ($i = 0; $i -lt 3 -and [W]::GetForegroundWindow() -ne $h; $i++) {
        [W]::keybd_event(0x1B, 0, 0, [UIntPtr]::Zero); [W]::keybd_event(0x1B, 0, 2, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 700
        [W]::SetForegroundWindow($h) | Out-Null
        Start-Sleep -Milliseconds 300
    }
    Start-Sleep -Milliseconds 500
    $r = New-Object W+RECT; [W]::GetWindowRect($h, [ref]$r) | Out-Null
    $size = "$($r.R - $r.L)x$($r.B - $r.T) at $($r.L),$($r.T)"
    # the title bar must be on the screen, where the mouse can take it (the runners' screen is small, 1024 x 768)
    if ($r.T -lt -8) { $fail += "title bar above the screen" }
    if ($r.B -gt [System.Windows.Forms.Screen]::PrimaryScreen.Bounds.Bottom + 8) { $fail += "window below the screen" }
    $bmp = New-Object System.Drawing.Bitmap 1920, 1200
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
    $bmp.Save((Join-Path $OutDir "$Label.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    # and the app's window alone, without its borders: what is behind it may change between two pictures
    $part = New-Object System.Drawing.Rectangle ([Math]::Max($r.L + 10, 0)), ([Math]::Max($r.T + 4, 0)), ($r.R - $r.L - 20), ($r.B - $r.T - 14)
    $part.Intersect((New-Object System.Drawing.Rectangle 0, 0, 1920, 1200))
    $own = $bmp.Clone($part, $bmp.PixelFormat); $own.Save((Join-Path $OutDir "$Label-window.png"), [System.Drawing.Imaging.ImageFormat]::Png); $own.Dispose()
    # spread of brightness over the window's part of the screen: a drawn console is ~30, a blank window ~0
    $vals = @()
    $x0 = [Math]::Max($r.L, 0); $y0 = [Math]::Max($r.T, 0)
    $x1 = [Math]::Min($r.R, 1919); $y1 = [Math]::Min($r.B, 1199)
    for ($y = $y0 + 40; $y -lt $y1; $y += 12) { for ($x = $x0 + 4; $x -lt $x1; $x += 12) {
        $c = $bmp.GetPixel($x, $y); $vals += (0.299 * $c.R + 0.587 * $c.G + 0.114 * $c.B) / 2.55 } }
    if ($vals.Count -gt 10) {
        $m = ($vals | Measure-Object -Average).Average
        $std = [Math]::Round([Math]::Sqrt((($vals | ForEach-Object { ($_ - $m) * ($_ - $m) }) | Measure-Object -Average).Average), 1)
    }
    if ($std -ge 0 -and $std -lt 5) { $fail += "window not drawn (brightness spread $std)" }
    $g.Dispose(); $bmp.Dispose()
    if ($env:SSO25_KEYBOARD_BUTTON -eq "1") {
        $sizes = @()
        for ($i = 0; $i -le 6; $i++) {
            $c = New-Object W+RECT; [W]::GetClientRect($h, [ref]$c) | Out-Null
            $sizes += "$($c.R)x$($c.B)"
            if ($i -eq 6) { break }
            $at = New-Object W+POINT; $at.X = $c.R - 145; $at.Y = 14; [W]::ClientToScreen($h, [ref]$at) | Out-Null
            [W]::SetCursorPos($at.X, $at.Y) | Out-Null; Start-Sleep -Milliseconds 300
            [W]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 80; [W]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
            Start-Sleep -Milliseconds 1500
        }
        $size += ", with the keyboard opened and closed: $($sizes -join ' ')"
        $widths = @($sizes | ForEach-Object { $_.Split('x')[0] } | Sort-Object -Unique)
        if ($sizes[1] -eq $sizes[0]) { $fail += "the on-screen keyboard did not open" }
        if ($widths.Count -ne 1 -or $sizes[6] -ne $sizes[0]) { $fail += "the window did not keep its size" }
    }
}
if ($p.HasExited) { $fail += "quit by itself (exit code $($p.ExitCode))" }
else {
    $p.CloseMainWindow() | Out-Null
    if (-not $p.WaitForExit(15000)) { $fail += "did not quit after its window was closed"; $p.Kill() }
    elseif ($p.ExitCode -ne 0) { $fail += "exit code $($p.ExitCode) after close" }
}
$status = if ($fail.Count -eq 0) { "PASS" } else { "FAIL" }
Write-Output "RESULT $Label $status window=$size spread=$std $($fail -join '; ')"
if ($fail.Count -gt 0) { exit 1 } else { exit 0 }
