# 產生「背景改圖檔載入」Phase 1 用的佔位背景圖（程式生成，非正式美術）。
# 用法（從專案根目錄）：
#   pwsh -File tools/gen_placeholder_backgrounds.ps1
# 輸出到 assets/backgrounds/：menu_bg.png / sky_stage_{1..4}.png / thumb_stage_{1..4}.png
# 規格對應 docs/BACKGROUND_TEXTURE_PLAN.md §3：
#   天空 2048x256 水平無縫 tile；卡片 500x280（2x of 250x140）；選單 1280x720。
# 正式美術可直接以同名檔案覆蓋；執行中按 F1 -> Reload Textures 即可看到。
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $PSScriptRoot
$out  = Join-Path $root 'assets/backgrounds'
New-Item -ItemType Directory -Force $out | Out-Null

function C([string]$hex, [int]$a = 255) {
    $h = $hex.TrimStart('#')
    [System.Drawing.Color]::FromArgb($a, [Convert]::ToInt32($h.Substring(0,2),16),
        [Convert]::ToInt32($h.Substring(2,2),16), [Convert]::ToInt32($h.Substring(4,2),16))
}

function New-Canvas([int]$w, [int]$h) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    return @{ Bmp = $bmp; G = $g }
}

function Fill-VGradient($g, [int]$w, [int]$h, $top, $bot) {
    $rect = New-Object System.Drawing.Rectangle 0, 0, $w, $h
    $br = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, $top, $bot, 90.0
    $g.FillRectangle($br, $rect); $br.Dispose()
}

# 水平無縫：形狀在 x 與 x±W 各畫一次
function Wrap-Ellipse($g, $brush, [double]$x, [double]$y, [double]$w, [double]$h, [int]$period) {
    foreach ($dx in -$period, 0, $period) { $g.FillEllipse($brush, [single]($x + $dx), [single]$y, [single]$w, [single]$h) }
}
function Wrap-Rect($g, $brush, [double]$x, [double]$y, [double]$w, [double]$h, [int]$period) {
    foreach ($dx in -$period, 0, $period) { $g.FillRectangle($brush, [single]($x + $dx), [single]$y, [single]$w, [single]$h) }
}

# 天空底部最後 8px 漸變到地面色（避免與地面接縫出現硬邊）
function Fade-Bottom($g, [int]$w, [int]$h, $groundCol) {
    $rect = New-Object System.Drawing.Rectangle 0, ($h - 8), $w, 8
    $br = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect,
        ([System.Drawing.Color]::FromArgb(0, $groundCol)), $groundCol, 90.0
    $g.FillRectangle($br, $rect); $br.Dispose()
}

$stages = @(
    @{ n = 1; top = '#162447'; bot = '#2d4f8e'; ground = '#1C262E'; kind = 'palms'  },
    @{ n = 2; top = '#0f0c29'; bot = '#302b63'; ground = '#1C262E'; kind = 'neon'   },
    @{ n = 3; top = '#132a13'; bot = '#31572c'; ground = '#1C262E'; kind = 'forest' },
    @{ n = 4; top = '#5c2c06'; bot = '#b85d19'; ground = '#5C4028'; kind = 'desert' }
)

function Draw-SkyDecor($g, [int]$W, [int]$H, $s) {
    $rnd = New-Object System.Random (1000 + $s.n)
    switch ($s.kind) {
        'palms' {   # 太陽 + 雲（上 60% 以內）
            $sun = New-Object System.Drawing.SolidBrush (C '#fde68a' 230)
            Wrap-Ellipse $g $sun 1450 36 70 70 $W
            $cloud = New-Object System.Drawing.SolidBrush (C '#e2e8f0' 120)
            for ($i = 0; $i -lt 10; $i++) {
                $cx = $rnd.Next(0, $W); $cy = $rnd.Next(14, [int]($H * 0.5)); $cw = $rnd.Next(120, 260)
                Wrap-Ellipse $g $cloud $cx $cy $cw 26 $W
                Wrap-Ellipse $g $cloud ($cx + $cw * 0.25) ($cy - 12) ($cw * 0.5) 28 $W
            }
        }
        'neon' {    # 星點 + 遠景天際線 + 霓虹窗
            $star = New-Object System.Drawing.SolidBrush (C '#e0e7ff' 200)
            for ($i = 0; $i -lt 70; $i++) { Wrap-Rect $g $star $rnd.Next(0, $W) $rnd.Next(4, [int]($H * 0.55)) 2 2 $W }
            $bld = New-Object System.Drawing.SolidBrush (C '#0b0820' 235)
            $neon = @((C '#f472b6' 220), (C '#22d3ee' 220), (C '#a78bfa' 220))
            $x = 0
            while ($x -lt $W) {
                $bw = $rnd.Next(40, 110); $bh = $rnd.Next(40, 120)
                Wrap-Rect $g $bld $x ($H - 8 - $bh) $bw $bh $W
                for ($wy = $H - 8 - $bh + 8; $wy -lt $H - 18; $wy += 14) {
                    if ($rnd.Next(0, 3) -eq 0) {
                        $wb = New-Object System.Drawing.SolidBrush $neon[$rnd.Next(0, 3)]
                        Wrap-Rect $g $wb ($x + 8) $wy 6 5 $W; $wb.Dispose()
                    }
                }
                $x += $bw + $rnd.Next(2, 10)
            }
        }
        'forest' {  # 山稜 + 霧帶
            $m1 = New-Object System.Drawing.SolidBrush (C '#0f2a14' 200)
            $m2 = New-Object System.Drawing.SolidBrush (C '#1c3d1f' 220)
            foreach ($layer in @(@{b=$m1; base=$H*0.55; amp=60.0; f=3}, @{b=$m2; base=$H*0.72; amp=40.0; f=5})) {
                $pts = New-Object System.Collections.Generic.List[System.Drawing.PointF]
                for ($x = 0; $x -le $W; $x += 16) {
                    $y = $layer.base - $layer.amp * (0.5 + 0.5 * [Math]::Sin(2 * [Math]::PI * $layer.f * $x / $W))
                    $pts.Add((New-Object System.Drawing.PointF ([single]$x), ([single]$y)))
                }
                $pts.Add((New-Object System.Drawing.PointF ([single]$W), ([single]$H)))
                $pts.Add((New-Object System.Drawing.PointF 0, ([single]$H)))
                $g.FillPolygon($layer.b, $pts.ToArray())
            }
            $mist = New-Object System.Drawing.SolidBrush (C '#d1fae5' 40)
            for ($i = 0; $i -lt 8; $i++) { Wrap-Ellipse $g $mist $rnd.Next(0, $W) $rnd.Next(30, [int]($H * 0.5)) 300 30 $W }
        }
        'desert' {  # 沙塵團 + 暗紅太陽
            $sun = New-Object System.Drawing.SolidBrush (C '#fca5a5' 150)
            Wrap-Ellipse $g $sun 500 40 90 90 $W
            $dust = New-Object System.Drawing.SolidBrush (C '#f59e0b' 55)
            for ($i = 0; $i -lt 14; $i++) { Wrap-Ellipse $g $dust $rnd.Next(0, $W) $rnd.Next(10, [int]($H * 0.55)) $rnd.Next(160, 380) 34 $W }
            $dune = New-Object System.Drawing.SolidBrush (C '#7c3f12' 200)
            $pts = New-Object System.Collections.Generic.List[System.Drawing.PointF]
            for ($x = 0; $x -le $W; $x += 16) {
                $y = $H * 0.78 - 18 * (0.5 + 0.5 * [Math]::Sin(2 * [Math]::PI * 4 * $x / $W))
                $pts.Add((New-Object System.Drawing.PointF ([single]$x), ([single]$y)))
            }
            $pts.Add((New-Object System.Drawing.PointF ([single]$W), ([single]$H)))
            $pts.Add((New-Object System.Drawing.PointF 0, ([single]$H)))
            $g.FillPolygon($dune, $pts.ToArray())
        }
    }
}

foreach ($s in $stages) {
    # --- 天空 2048x256（水平無縫 tile）---
    $W = 2048; $H = 256
    $cv = New-Canvas $W $H
    Fill-VGradient $cv.G $W $H (C $s.top) (C $s.bot)
    Draw-SkyDecor $cv.G $W $H $s
    Fade-Bottom $cv.G $W $H (C $s.ground)
    $cv.Bmp.Save((Join-Path $out ("sky_stage_{0}.png" -f $s.n)), [System.Drawing.Imaging.ImageFormat]::Png)
    $cv.G.Dispose(); $cv.Bmp.Dispose()

    # --- 卡片縮圖 500x280：取天空圖縮放 + 關卡編號浮水印 ---
    $tw = 500; $th = 280
    $tv = New-Canvas $tw $th
    Fill-VGradient $tv.G $tw $th (C $s.top) (C $s.bot)
    $sky = [System.Drawing.Image]::FromFile((Join-Path $out ("sky_stage_{0}.png" -f $s.n)))
    $tv.G.InterpolationMode = 'HighQualityBicubic'
    $tv.G.DrawImage($sky, (New-Object System.Drawing.Rectangle 0, 0, $tw, 150),
        (New-Object System.Drawing.Rectangle 0, 0, 1280, 215), [System.Drawing.GraphicsUnit]::Pixel)
    $sky.Dispose()
    $gb = New-Object System.Drawing.SolidBrush (C $s.ground)
    $tv.G.FillRectangle($gb, 0, 150, $tw, $th - 150)
    $road = New-Object System.Drawing.SolidBrush (C '#2f343f')
    $tv.G.FillPolygon($road, [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF 235, 150), (New-Object System.Drawing.PointF 265, 150),
        (New-Object System.Drawing.PointF 440, $th), (New-Object System.Drawing.PointF 60, $th)))
    $tv.Bmp.Save((Join-Path $out ("thumb_stage_{0}.png" -f $s.n)), [System.Drawing.Imaging.ImageFormat]::Png)
    $tv.G.Dispose(); $tv.Bmp.Dispose()
}

# --- 選單背景 1280x720 ---
$mv = New-Canvas 1280 720
Fill-VGradient $mv.G 1280 720 (C '#090D16') (C '#1e293b')
$rnd = New-Object System.Random 7
$glow = New-Object System.Drawing.SolidBrush (C '#38bdf8' 18)
for ($i = 0; $i -lt 6; $i++) { $mv.G.FillEllipse($glow, $rnd.Next(0, 1000), $rnd.Next(40, 260), $rnd.Next(200, 420), $rnd.Next(60, 140)) }
$star = New-Object System.Drawing.SolidBrush (C '#e0f2fe' 160)
for ($i = 0; $i -lt 90; $i++) { $mv.G.FillRectangle($star, $rnd.Next(0, 1280), $rnd.Next(0, 330), 2, 2) }
$mv.Bmp.Save((Join-Path $out 'menu_bg.png'), [System.Drawing.Imaging.ImageFormat]::Png)
$mv.G.Dispose(); $mv.Bmp.Dispose()

Get-ChildItem $out -Filter *.png | ForEach-Object { '{0,-20} {1,8} bytes' -f $_.Name, $_.Length }
