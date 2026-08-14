Add-Type -AssemblyName System.Drawing

$outDir = "F:\Usuarios\Krypto\Escritorio\CODE\pzch\valkur_source\banners"
if (-not (Test-Path -LiteralPath $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }

function C {
    param($a, $r, $g, $b)
    return [System.Drawing.Color]::FromArgb($a, $r, $g, $b)
}

function Draw-HUDBackground {
    param($g, $w, $h)
    $top    = C 255 7 11 16
    $bottom = C 255 14 24 38
    $rect   = New-Object System.Drawing.Rectangle(0, 0, $w, $h)
    $brush  = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, $top, $bottom, 90)
    $g.FillRectangle($brush, $rect)
    $brush.Dispose()
}

function Draw-Scanlines {
    param($g, $w, $h)
    $pen = New-Object System.Drawing.Pen((C 18 140 200 255), 1)
    for ($y = 0; $y -lt $h; $y += 4) {
        $g.DrawLine($pen, 0, $y, $w, $y)
    }
    $pen.Dispose()
}

function Draw-Grid {
    param($g, $w, $h, $step)
    $pen = New-Object System.Drawing.Pen((C 26 56 96 140), 1)
    for ($x = 0; $x -le $w; $x += $step) {
        $g.DrawLine($pen, $x, 0, $x, $h)
    }
    for ($y = 0; $y -le $h; $y += $step) {
        $g.DrawLine($pen, 0, $y, $w, $y)
    }
    $pen.Dispose()
}

function Draw-RadarSweep {
    param($g, $cx, $cy, $radius)
    $dark  = New-Object System.Drawing.Pen((C 60 34 211 238), 1)
    $mid   = New-Object System.Drawing.Pen((C 110 34 211 238), 1)
    $outer = New-Object System.Drawing.Pen((C 200 34 211 238), 2)

    $g.DrawEllipse($dark, ($cx - $radius), ($cy - $radius), (2 * $radius), (2 * $radius))
    $r2 = [int]($radius * 0.66)
    $g.DrawEllipse($mid, ($cx - $r2), ($cy - $r2), (2 * $r2), (2 * $r2))
    $r3 = [int]($radius * 0.33)
    $g.DrawEllipse($mid, ($cx - $r3), ($cy - $r3), (2 * $r3), (2 * $r3))
    $g.DrawEllipse($outer, ($cx - $radius), ($cy - $radius), (2 * $radius), (2 * $radius))

    $tick = New-Object System.Drawing.Pen((C 160 34 211 238), 1)
    foreach ($deg in 0, 45, 90, 135, 180, 225, 270, 315) {
        $rad = $deg * [Math]::PI / 180.0
        $x1 = $cx + [Math]::Cos($rad) * ($radius - 2)
        $y1 = $cy + [Math]::Sin($rad) * ($radius - 2)
        $x2 = $cx + [Math]::Cos($rad) * ($radius - 8)
        $y2 = $cy + [Math]::Sin($rad) * ($radius - 8)
        $g.DrawLine($tick, [single]$x1, [single]$y1, [single]$x2, [single]$y2)
    }
    $tick.Dispose()

    $sweepRect = New-Object System.Drawing.Rectangle(($cx - $radius), ($cy - $radius), (2 * $radius), (2 * $radius))
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddPie($sweepRect, -60, 55)
    $sweepBrush = New-Object System.Drawing.SolidBrush((C 55 34 211 238))
    $g.FillPath($sweepBrush, $path)
    $sweepBrush.Dispose()
    $path.Dispose()

    $linePen = New-Object System.Drawing.Pen((C 230 34 211 238), 2)
    $rad = -60 * [Math]::PI / 180.0
    $lx = $cx + [Math]::Cos($rad) * $radius
    $ly = $cy + [Math]::Sin($rad) * $radius
    $g.DrawLine($linePen, $cx, $cy, [single]$lx, [single]$ly)
    $linePen.Dispose()

    $dark.Dispose(); $mid.Dispose(); $outer.Dispose()
}

function Draw-CenteredTitle {
    param($g, $w, $cy, $title, $subtitle, $titleSize, $subSize)
    $shadow = New-Object System.Drawing.SolidBrush((C 140 0 0 0))
    $tFont  = New-Object System.Drawing.Font("Segoe UI", $titleSize, [System.Drawing.FontStyle]::Bold)
    $sFont  = New-Object System.Drawing.Font("Consolas", $subSize, [System.Drawing.FontStyle]::Bold)

    $tSize = $g.MeasureString($title, $tFont)
    $sSize = $g.MeasureString($subtitle, $sFont)
    $x = [int](($w - $tSize.Width) / 2)
    $y = [int]($cy - $tSize.Height / 2)
    $subY = $y + [int]($tSize.Height) + 6
    $sx = [int](($w - $sSize.Width) / 2)

    $g.DrawString($title, $tFont, $shadow, [single]($x + 2), [single]($y + 3))
    $g.DrawString($subtitle, $sFont, $shadow, [single]($sx + 2), [single]($subY + 3))

    $tRect = New-Object System.Drawing.Rectangle(0, 0, $w, $w)
    $grad  = New-Object System.Drawing.Drawing2D.LinearGradientBrush($tRect, (C 255 232 244 255), (C 255 34 211 238), 0)
    $g.DrawString($title, $tFont, $grad, [single]$x, [single]$y)

    $sBrush = New-Object System.Drawing.SolidBrush((C 235 125 211 252))
    $g.DrawString($subtitle, $sFont, $sBrush, [single]$sx, [single]$subY)

    $sBrush.Dispose(); $grad.Dispose(); $tFont.Dispose(); $sFont.Dispose(); $shadow.Dispose()
}

function New-ServerIcon {
    param($outPath)
    $w = 512
    $bmp = New-Object System.Drawing.Bitmap($w, $w)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

    Draw-HUDBackground -g $g -w $w -h $w
    Draw-Grid -g $g -w $w -h $w -step 40
    Draw-Scanlines -g $g -w $w -h $w

    $rr = 150
    Draw-RadarSweep -g $g -cx 256 -cy 210 -radius $rr

    Draw-CenteredTitle -g $g -w $w -cy 360 -title "PZ" -subtitle "HELPER" -titleSize 120 -subSize 40

    # accent bar under title block
    $linePen = New-Object System.Drawing.Pen((C 255 34 211 238), 3)
    $g.DrawLine($linePen, 96, 430, 416, 430)
    $linePen.Dispose()

    $g.Dispose()
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "OK: $outPath"
}

function New-WelcomeBanner {
    param($outPath)
    $w = 1600
    $h = 500
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

    Draw-HUDBackground -g $g -w $w -h $h
    Draw-Grid -g $g -w $w -h $h -step 40
    Draw-Scanlines -g $g -w $w -h $h

    $rr = 180
    Draw-RadarSweep -g $g -cx ($w - $rr - 60) -cy ([int]($h * 0.5)) -radius $rr

    Draw-CenteredTitle -g $g -w ($w * 0.62) -cy 130 -title "BIENVENIDO A" -subtitle "PROJECT ZOMBOID HELPER" -titleSize 56 -subSize 40

    # subtitle line
    $shadow = New-Object System.Drawing.SolidBrush((C 140 0 0 0))
    $font = New-Object System.Drawing.Font("Consolas", 26, [System.Drawing.FontStyle]::Bold)
    $text = "ESP | RADAR | SURVIVAL TOOLKIT | v0.4.0"
    $sSize = $g.MeasureString($text, $font)
    $x = [int](($w * 0.62 - $sSize.Width) / 2)
    $g.DrawString($text, $font, $shadow, [single]($x + 2), 322)
    $brush = New-Object System.Drawing.SolidBrush((C 235 125 211 252))
    $g.DrawString($text, $font, $brush, [single]$x, 320)
    $brush.Dispose(); $font.Dispose(); $shadow.Dispose()

    # accent lines
    $pen = New-Object System.Drawing.Pen((C 255 34 211 238), 3)
    $g.DrawLine($pen, [single]($w * 0.18), 395, [single]($w * 0.44), 395)
    $pen.Dispose()

    $g.Dispose()
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "OK: $outPath"
}

New-ServerIcon -outPath "$outDir\server_icon.png"
New-WelcomeBanner -outPath "$outDir\welcome_banner.png"
