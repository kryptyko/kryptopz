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

function Draw-Reticle {
    param($g, $cx, $cy, $gap, $len, $size)
    $pen = New-Object System.Drawing.Pen((C 200 56 189 248), 1)
    $g.DrawLine($pen, ($cx - $gap - $len), $cy, ($cx - $gap), $cy)
    $g.DrawLine($pen, ($cx + $gap), $cy, ($cx + $gap + $len), $cy)
    $g.DrawLine($pen, $cx, ($cy - $gap - $len), $cx, ($cy - $gap))
    $g.DrawLine($pen, $cx, ($cy + $gap), $cx, ($cy + $gap + $len))
    $c = New-Object System.Drawing.Pen((C 120 34 211 238), 1)
    $g.DrawLine($c, ($cx - $gap), ($cy - $gap), ($cx - $gap + $size), ($cy - $gap))
    $g.DrawLine($c, ($cx - $gap), ($cy - $gap), ($cx - $gap), ($cy - $gap + $size))
    $g.DrawLine($c, ($cx + $gap), ($cy - $gap), ($cx + $gap - $size), ($cy - $gap))
    $g.DrawLine($c, ($cx + $gap), ($cy - $gap), ($cx + $gap), ($cy - $gap + $size))
    $g.DrawLine($c, ($cx - $gap), ($cy + $gap), ($cx - $gap + $size), ($cy + $gap))
    $g.DrawLine($c, ($cx - $gap), ($cy + $gap), ($cx - $gap), ($cy + $gap - $size))
    $g.DrawLine($c, ($cx + $gap), ($cy + $gap), ($cx + $gap - $size), ($cy + $gap))
    $g.DrawLine($c, ($cx + $gap), ($cy + $gap), ($cx + $gap), ($cy + $gap - $size))
    $c.Dispose()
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

function Draw-Boxes {
    param($g, $x, $y, $w, $h, $label)
    $pen = New-Object System.Drawing.Pen((C 160 56 189 248), 1)
    $g.DrawRectangle($pen, $x, $y, $w, $h)
    $font = New-Object System.Drawing.Font("Consolas", 8, [System.Drawing.FontStyle]::Bold)
    $brush = New-Object System.Drawing.SolidBrush((C 220 125 211 252))
    $g.DrawString($label, $font, $brush, [single]$x, [single]($y - 13))
    $brush.Dispose(); $font.Dispose(); $pen.Dispose()
}

function Draw-Title {
    param($g, $x, $y, $title, $subtitle, $titleSize, $subSize)
    $shadow = New-Object System.Drawing.SolidBrush((C 140 0 0 0))
    $tFont  = New-Object System.Drawing.Font("Segoe UI", $titleSize, [System.Drawing.FontStyle]::Bold)
    $sFont  = New-Object System.Drawing.Font("Consolas", $subSize, [System.Drawing.FontStyle]::Bold)

    $subY  = $y + [int]($titleSize * 1.35)
    $lineY = $subY + $subSize + 14

    $g.DrawString($title, $tFont, $shadow, [single]($x + 2), [single]($y + 3))
    $g.DrawString($subtitle, $sFont, $shadow, [single]($x + 2), [single]($subY + 3))

    $tRect = New-Object System.Drawing.Rectangle($x, $y, 900, 160)
    $grad  = New-Object System.Drawing.Drawing2D.LinearGradientBrush($tRect, (C 255 232 244 255), (C 255 34 211 238), 0)
    $g.DrawString($title, $tFont, $grad, [single]$x, [single]$y)

    $sBrush = New-Object System.Drawing.SolidBrush((C 235 125 211 252))
    $g.DrawString($subtitle, $sFont, $sBrush, [single]$x, [single]$subY)

    $linePen = New-Object System.Drawing.Pen((C 255 34 211 238), 2)
    $g.DrawLine($linePen, [single]$x, [single]$lineY, [single]($x + 240), [single]$lineY)

    $linePen.Dispose(); $sBrush.Dispose(); $grad.Dispose()
    $tFont.Dispose(); $sFont.Dispose(); $shadow.Dispose()
}

function New-Banner {
    param($w, $h, $outPath, $titleSize, $subSize)
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

    Draw-HUDBackground -g $g -w $w -h $h
    Draw-Grid -g $g -w $w -h $h -step 40
    Draw-Scanlines -g $g -w $w -h $h

    $rr = [int]($h * 0.42)
    $rx = $w - $rr - 20
    $ry = [int]($h * 0.5)
    Draw-RadarSweep -g $g -cx $rx -cy $ry -radius $rr

    Draw-Reticle -g $g -cx 30 -cy 30 -gap 6 -len 14 -size 8
    Draw-Reticle -g $g -cx ($w - 30) -cy 30 -gap 6 -len 14 -size 8
    Draw-Reticle -g $g -cx 30 -cy ($h - 30) -gap 6 -len 14 -size 8

    $by = $h - 38
    Draw-Boxes -g $g -x 20 -y $by -w 70 -h 16 -label "STATUS: OK"
    Draw-Boxes -g $g -x 100 -y $by -w 60 -h 16 -label "ESP: ON"
    Draw-Boxes -g $g -x 170 -y $by -w 58 -h 16 -label "RADAR: ON"

    $ty = [int]($h * 0.33)
    Draw-Title -g $g -x 36 -y $ty -title "Project ZomboidHelper" -subtitle "ESP  |  RADAR  |  SURVIVAL TOOLKIT  |  v0.4.0" -titleSize $titleSize -subSize $subSize

    $g.Dispose()
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "OK: $outPath"
}

New-Banner -w 600 -h 240 -outPath "$outDir\profile_banner.png" -titleSize 26 -subSize 10
New-Banner -w 960 -h 540 -outPath "$outDir\server_banner.png" -titleSize 46 -subSize 17
