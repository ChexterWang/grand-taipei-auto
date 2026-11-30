# 啟動遊戲並依「步驟腳本」送出按鍵/滑鼠點擊，逐步擷取遊戲視窗畫面（供視覺回歸與報告用）。
# 用法（從專案根目錄；先 build）：
#   pwsh -File tools/capture_game.ps1 -Exe build/debug/Debug/GrandTaipeiAuto.exe -OutDir build/verify -Steps "wait:3;shot:menu;key:T;wait:2;shot:play"
# Steps 以 ; 分隔：
#   wait:<秒>   shot:<name>   key:<單鍵 A-Z|ENTER|SPACE|ESC|F1|LEFT|RIGHT|UP|DOWN|BACK>   click:<x>,<y>（遊戲座標 1280x720）
#   hold:<KEY>,<秒>（按住按鍵一段時間，例：hold:RIGHT,0.5）
param(
    [string]$Exe = 'build/debug/Debug/GrandTaipeiAuto.exe',
    [string]$OutDir = 'build/verify',
    [string]$Steps = 'wait:3;shot:menu',
    [string]$WorkDir = ''
)
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class W32 {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr e);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    public static void Focus(IntPtr h) { keybd_event(0x12, 0, 0, UIntPtr.Zero); SetForegroundWindow(h); keybd_event(0x12, 0, 2, UIntPtr.Zero); }
    [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
    // GLFW 以 scancode 辨識按鍵：必須帶 scancode；方向鍵屬 extended key
    public static void Key(byte vk, bool up) { uint f = up ? 2u : 0u; if (vk >= 0x25 && vk <= 0x28) f |= 1u; keybd_event(vk, (byte)MapVirtualKey(vk, 0), f, UIntPtr.Zero); }
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    // 找出該 pid 的 GLFW 視窗（遊戲為主控台程式，Process.MainWindowHandle 會回傳主控台視窗）
    public static IntPtr FindGlfw(uint pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p != pid) return true;
            var sb = new System.Text.StringBuilder(64); GetClassName(h, sb, 64);
            if (sb.ToString().StartsWith("GLFW") && IsWindowVisible(h)) { found = h; return false; } return true; }, IntPtr.Zero);
        return found; }
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
}
'@
[void][W32]::SetProcessDPIAware()

$root = (Get-Location).Path
if ($WorkDir -eq '') { $WorkDir = $root }          # 以專案根目錄為工作目錄 → 讀原始 assets/
$exePath = (Resolve-Path $Exe).Path
$out = Join-Path $root $OutDir
New-Item -ItemType Directory -Force $out | Out-Null

$proc = Start-Process -FilePath $exePath -WorkingDirectory $WorkDir -PassThru
try {
    $h = [IntPtr]::Zero
    for ($i = 0; $i -lt 60 -and $h -eq [IntPtr]::Zero; $i++) {
        Start-Sleep -Milliseconds 250; $h = [W32]::FindGlfw([uint32]$proc.Id)
    }
    if ($h -eq [IntPtr]::Zero) { throw 'game window not found' }
    [void][W32]::SetWindowPos($h, [IntPtr](-1), 40, 40, 0, 0, 0x0001)   # HWND_TOPMOST，避免被主控台視窗遮住
    [W32]::Focus($h)

    $vk = @{ ENTER = 0x0D; SPACE = 0x20; ESC = 0x1B; F1 = 0x70; LEFT = 0x25; UP = 0x26; RIGHT = 0x27; DOWN = 0x28; BACK = 0x08; SHIFT = 0x10 }
    function Get-Vk([string]$k) { if ($vk.ContainsKey($k)) { return [byte]$vk[$k] } else { return [byte][char]$k.ToUpper() } }
    function Key-Down([byte]$v) { [W32]::Key($v, $false) }
    function Key-Up([byte]$v)   { [W32]::Key($v, $true) }
    function Client-Origin { $p = New-Object W32+POINT; [void][W32]::ClientToScreen($h, [ref]$p); $r = New-Object W32+RECT; [void][W32]::GetClientRect($h, [ref]$r); return @{ X = $p.X; Y = $p.Y; W = $r.R; H = $r.B } }
    function Take-Shot([string]$name) {
        $o = Client-Origin
        $bmp = New-Object System.Drawing.Bitmap $o.W, $o.H
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($o.X, $o.Y, 0, 0, (New-Object System.Drawing.Size $o.W, $o.H))
        $file = Join-Path $out "$name.png"
        $bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png)
        $g.Dispose(); $bmp.Dispose()
        "shot -> $file ($($o.W)x$($o.H))"
    }

    foreach ($step in $Steps.Split(';')) {
        $name, $arg = $step.Split(':', 2)
        switch ($name) {
            'wait'  { Start-Sleep -Milliseconds ([int]([double]$arg * 1000)) }
            'key'   { [W32]::Focus($h); $v = Get-Vk $arg; Key-Down $v; Start-Sleep -Milliseconds 90; Key-Up $v; Start-Sleep -Milliseconds 150 }
            # hold:<KEY>[+<KEY>...],<秒>[,<截圖名>]：同時按住多個鍵（例 SHIFT+D）；有第三欄就在放開之前截圖（拍到「按住中」的畫面）
            'hold'  {
                $p = $arg.Split(',')
                $vs = @($p[0].Split('+') | ForEach-Object { Get-Vk $_ })
                foreach ($v in $vs) { Key-Down $v }
                Start-Sleep -Milliseconds ([int]([double]$p[1] * 1000))
                if ($p.Count -ge 3) { Take-Shot $p[2] }
                foreach ($v in $vs) { Key-Up $v }
            }
            'click' {
                $x, $y = $arg.Split(',') | ForEach-Object { [double]$_ }
                $o = Client-Origin
                [W32]::Focus($h)
                [void][W32]::SetCursorPos([int]($o.X + $x * $o.W / 1280.0), [int]($o.Y + $y * $o.H / 720.0))
                Start-Sleep -Milliseconds 120
                [W32]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 80; [W32]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
                Start-Sleep -Milliseconds 200
            }
            'shot'  { Take-Shot $arg }
            default { throw "unknown step: $step" }
        }
    }
} finally {
    if (-not $proc.HasExited) { $proc.CloseMainWindow() | Out-Null; Start-Sleep -Milliseconds 500; if (-not $proc.HasExited) { $proc.Kill() } }
}
