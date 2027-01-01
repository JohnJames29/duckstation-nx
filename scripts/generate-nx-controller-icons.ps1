# SPDX-License-Identifier: GPL-3.0-or-later
# Direct vector trace of the user's supplied Nintendo Switch controller drawings
# (Pro Controller, Paired Vertical Joy-Con, Horizontal Right & Left Joy-Con,
# and Handheld Mode) using the approved 14 / 9 / 7 / 5.85 uniform stroke weights.
#
# Outputs:
#   - 8 pure-white tintable straight-RGBA hollow outline PNGs in data/resources/nx/controllers/
#     (4x supersampled -> HighQualityBicubic downsampled for crisp non-mipmapped rendering)
#   - 5 matching traced reference SVGs in extras/controller-vectors/ (outside RomFS)
#   - Optional contact sheet preview in $PreviewPath

param(
    [string]$PreviewPath = ""
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot  = Split-Path -Parent $ScriptDir
$OutPngDir = Join-Path $RepoRoot "data\resources\nx\controllers"
$OutSvgDir = Join-Path $RepoRoot "extras\controller-vectors"

New-Item -ItemType Directory -Force -Path $OutPngDir | Out-Null
New-Item -ItemType Directory -Force -Path $OutSvgDir | Out-Null

# Remove any legacy or prior PNGs
Get-ChildItem $OutPngDir -File | Where-Object {
    $_.Name -like "ctrl_*.png" -or $_.Name -like "*_body.png" -or $_.Name -like "*_lines.png"
} | Remove-Item -Force

function F([double]$v) { return $v.ToString("0.0", [System.Globalization.CultureInfo]::InvariantCulture) }
function MirrorX([double]$x, [double]$mid) { return (2.0 * $mid - $x) }

function New-WhitePen([float]$Width) {
    $p = New-Object System.Drawing.Pen ([System.Drawing.Color]::White), $Width
    $p.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $p.EndCap   = [System.Drawing.Drawing2D.LineCap]::Round
    $p.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    return $p
}

$SS = 4 # 4x supersample over final PNG resolution

function New-ScaledCanvas([double]$SrcW, [double]$SrcH, [int]$DstW, [int]$DstH) {
    $bmp = New-Object System.Drawing.Bitmap ($DstW * $SS), ($DstH * $SS), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.Clear([System.Drawing.Color]::Transparent)
    $sx = ($DstW * $SS) / $SrcW
    $sy = ($DstH * $SS) / $SrcH
    $g.ScaleTransform([float]$sx, [float]$sy)
    return @{ Bmp = $bmp; G = $g; DstW = $DstW; DstH = $DstH }
}

function Save-LayerPng($Canvas, [string]$Name) {
    $Canvas.G.Dispose()
    $out = New-Object System.Drawing.Bitmap $Canvas.DstW, $Canvas.DstH, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($out)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($Canvas.Bmp, (New-Object System.Drawing.Rectangle 0, 0, $Canvas.DstW, $Canvas.DstH))
    $g.Dispose()
    $Canvas.Bmp.Dispose()

    # Force pure-white RGB on every non-transparent pixel so ImGui tinting multiplies cleanly
    $rect = New-Object System.Drawing.Rectangle 0, 0, $out.Width, $out.Height
    $bd = $out.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadWrite, $out.PixelFormat)
    $bytes = [Math]::Abs($bd.Stride) * $out.Height
    $buf = New-Object byte[] $bytes
    [System.Runtime.InteropServices.Marshal]::Copy($bd.Scan0, $buf, 0, $bytes)
    for ($i = 0; $i -lt $bytes; $i += 4) {
        if ($buf[$i + 3] -gt 0) {
            $buf[$i] = 255; $buf[$i + 1] = 255; $buf[$i + 2] = 255
        } else {
            $buf[$i] = 0; $buf[$i + 1] = 0; $buf[$i + 2] = 0
        }
    }
    [System.Runtime.InteropServices.Marshal]::Copy($buf, 0, $bd.Scan0, $bytes)
    $out.UnlockBits($bd)

    $out.Save((Join-Path $OutPngDir $Name), [System.Drawing.Imaging.ImageFormat]::Png)
    $out.Dispose()
}

function Draw-DPadPoly($G, $Pen, [double]$cx, [double]$cy, [double]$arm, [double]$ht, [double]$ox, [double]$oy) {
    $pts = @(
        @(($cx - $ht), ($cy - $arm)), @(($cx + $ht), ($cy - $arm)),
        @(($cx + $ht), ($cy - $ht)),  @(($cx + $arm), ($cy - $ht)),
        @(($cx + $arm), ($cy + $ht)), @(($cx + $ht), ($cy + $ht)),
        @(($cx + $ht), ($cy + $arm)), @(($cx - $ht), ($cy + $arm)),
        @(($cx - $ht), ($cy + $ht)),  @(($cx - $arm), ($cy + $ht)),
        @(($cx - $arm), ($cy - $ht)), @(($cx - $ht), ($cy - $ht))
    )
    $pf = New-Object 'System.Drawing.PointF[]' 12
    for ($i = 0; $i -lt 12; $i++) {
        $pf[$i] = New-Object System.Drawing.PointF ([float]($pts[$i][0] + $ox)), ([float]($pts[$i][1] + $oy))
    }
    $G.DrawPolygon($Pen, $pf)
}

function Build-ProOuterPath([double]$ox, [double]$oy) {
    $mid = 473.5
    $segsLeft = @(
        @(473.5, 56.5,  415.0, 56.5,  355.0, 56.5,  302.0, 62.5),
        @(302.0, 62.5,  250.0, 68.5,  212.0, 84.5,  183.0, 109.0),
        @(183.0, 109.0, 162.0, 128.0, 152.0, 162.0, 145.5, 208.0),
        @(145.5, 208.0, 134.0, 274.0, 120.0, 344.0, 109.5, 412.0),
        @(109.5, 412.0, 101.0, 466.0, 101.0, 502.0, 114.0, 526.0),
        @(114.0, 526.0, 127.0, 550.0, 151.0, 561.5, 174.5, 561.5),
        @(174.5, 561.5, 198.0, 561.5, 217.0, 543.0, 236.0, 506.0),
        @(236.0, 506.0, 256.0, 466.0, 272.0, 434.0, 289.0, 415.0),
        @(289.0, 415.0, 297.0, 408.0, 314.0, 407.0, 473.5, 406.5)
    )
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.StartFigure()
    $svg = "M $(F ($segsLeft[0][0]+$ox)) $(F ($segsLeft[0][1]+$oy))"
    foreach ($s in $segsLeft) {
        $gp.AddBezier([float]($s[0]+$ox), [float]($s[1]+$oy), [float]($s[2]+$ox), [float]($s[3]+$oy),
                      [float]($s[4]+$ox), [float]($s[5]+$oy), [float]($s[6]+$ox), [float]($s[7]+$oy))
        $svg += " C $(F ($s[2]+$ox)) $(F ($s[3]+$oy)) $(F ($s[4]+$ox)) $(F ($s[5]+$oy)) $(F ($s[6]+$ox)) $(F ($s[7]+$oy))"
    }
    for ($i = $segsLeft.Count - 1; $i -ge 0; $i--) {
        $s = $segsLeft[$i]
        $x0 = (MirrorX $s[6] $mid) + $ox; $y0 = $s[7] + $oy
        $x1 = (MirrorX $s[4] $mid) + $ox; $y1 = $s[5] + $oy
        $x2 = (MirrorX $s[2] $mid) + $ox; $y2 = $s[3] + $oy
        $x3 = (MirrorX $s[0] $mid) + $ox; $y3 = $s[1] + $oy
        $gp.AddBezier([float]$x0, [float]$y0, [float]$x1, [float]$y1, [float]$x2, [float]$y2, [float]$x3, [float]$y3)
        $svg += " C $(F $x1) $(F $y1) $(F $x2) $(F $y2) $(F $x3) $(F $y3)"
    }
    $gp.CloseFigure()
    $svg += " Z"
    return @{ Path = $gp; SvgD = $svg }
}

function Build-ProShoulderArc([bool]$IsRight, [double]$ox, [double]$oy) {
    $mid = 473.5
    $pts = @(
        @(185.0, 106.0, 200.0, 74.0,  228.0, 56.0,  268.0, 49.0),
        @(268.0, 49.0,  302.0, 43.0,  334.0, 44.0,  358.0, 56.5)
    )
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.StartFigure()
    $svg = ""
    for ($i = 0; $i -lt $pts.Count; $i++) {
        $s = $pts[$i]
        $x0 = $s[0]; $x1 = $s[2]; $x2 = $s[4]; $x3 = $s[6]
        if ($IsRight) {
            $x0 = MirrorX $x0 $mid; $x1 = MirrorX $x1 $mid; $x2 = MirrorX $x2 $mid; $x3 = MirrorX $x3 $mid
        }
        $x0 += $ox; $x1 += $ox; $x2 += $ox; $x3 += $ox
        $y0 = $s[1] + $oy; $y1 = $s[3] + $oy; $y2 = $s[5] + $oy; $y3 = $s[7] + $oy
        if ($i -eq 0) { $svg = "M $(F $x0) $(F $y0)" }
        $gp.AddBezier([float]$x0, [float]$y0, [float]$x1, [float]$y1, [float]$x2, [float]$y2, [float]$x3, [float]$y3)
        $svg += " C $(F $x1) $(F $y1) $(F $x2) $(F $y2) $(F $x3) $(F $y3)"
    }
    return @{ Path = $gp; SvgD = $svg }
}

function Build-JoyConBodyPath([double]$x0, [double]$y0, [double]$W, [double]$H, [double]$rt, [double]$rb, [bool]$IsLeft) {
    $x1 = $x0 + $W; $y1 = $y0 + $H
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.StartFigure()
    $k = 0.5522847498
    if ($IsLeft) {
        $gp.AddLine([float]$x1, [float]$y0, [float]($x0+$rt), [float]$y0)
        $gp.AddBezier([float]($x0+$rt), [float]$y0, [float]($x0+$rt-$rt*$k), [float]$y0, [float]$x0, [float]($y0+$rt-$rt*$k), [float]$x0, [float]($y0+$rt))
        $gp.AddLine([float]$x0, [float]($y0+$rt), [float]$x0, [float]($y1-$rb))
        $gp.AddBezier([float]$x0, [float]($y1-$rb), [float]$x0, [float]($y1-$rb+$rb*$k), [float]($x0+$rb-$rb*$k), [float]$y1, [float]($x0+$rb), [float]$y1)
        $gp.AddLine([float]($x0+$rb), [float]$y1, [float]$x1, [float]$y1)
        $gp.AddLine([float]$x1, [float]$y1, [float]$x1, [float]$y0)
        $svg = "M $(F $x1) $(F $y0) H $(F ($x0+$rt)) C $(F ($x0+$rt-$rt*$k)) $(F $y0) $(F $x0) $(F ($y0+$rt-$rt*$k)) $(F $x0) $(F ($y0+$rt)) V $(F ($y1-$rb)) C $(F $x0) $(F ($y1-$rb+$rb*$k)) $(F ($x0+$rb-$rb*$k)) $(F $y1) $(F ($x0+$rb)) $(F $y1) H $(F $x1) Z"
    } else {
        $gp.AddLine([float]$x0, [float]$y0, [float]($x1-$rt), [float]$y0)
        $gp.AddBezier([float]($x1-$rt), [float]$y0, [float]($x1-$rt+$rt*$k), [float]$y0, [float]$x1, [float]($y0+$rt-$rt*$k), [float]$x1, [float]($y0+$rt))
        $gp.AddLine([float]$x1, [float]($y0+$rt), [float]$x1, [float]($y1-$rb))
        $gp.AddBezier([float]$x1, [float]($y1-$rb), [float]$x1, [float]($y1-$rb+$rb*$k), [float]($x1-$rb+$rb*$k), [float]$y1, [float]($x1-$rb), [float]$y1)
        $gp.AddLine([float]($x1-$rb), [float]$y1, [float]$x0, [float]$y1)
        $gp.AddLine([float]$x0, [float]$y1, [float]$x0, [float]$y0)
        $svg = "M $(F $x0) $(F $y0) H $(F ($x1-$rt)) C $(F ($x1-$rt+$rt*$k)) $(F $y0) $(F $x1) $(F ($y0+$rt-$rt*$k)) $(F $x1) $(F ($y0+$rt)) V $(F ($y1-$rb)) C $(F $x1) $(F ($y1-$rb+$rb*$k)) $(F ($x1-$rb+$rb*$k)) $(F $y1) $(F ($x1-$rb)) $(F $y1) H $(F $x0) Z"
    }
    $gp.CloseFigure()
    return @{ Path = $gp; SvgD = $svg }
}

function Build-JoyConShoulderArc([double]$x0, [double]$y0, [double]$W, [bool]$IsLeft) {
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.StartFigure()
    if ($IsLeft) {
        $p0x = $x0 + 17; $p0y = $y0 + 14
        $c1x = $x0 + 36; $c1y = $y0 - 4
        $c2x = $x0 + 68; $c2y = $y0 - 8
        $p3x = $x0 + 96; $p3y = $y0
    } else {
        $x1 = $x0 + $W
        $p0x = $x1 - 17; $p0y = $y0 + 14
        $c1x = $x1 - 36; $c1y = $y0 - 4
        $c2x = $x1 - 68; $c2y = $y0 - 8
        $p3x = $x1 - 96; $p3y = $y0
    }
    $gp.AddBezier([float]$p0x, [float]$p0y, [float]$c1x, [float]$c1y, [float]$c2x, [float]$c2y, [float]$p3x, [float]$p3y)
    $svg = "M $(F $p0x) $(F $p0y) C $(F $c1x) $(F $c1y) $(F $c2x) $(F $c2y) $(F $p3x) $(F $p3y)"
    return @{ Path = $gp; SvgD = $svg }
}

function Draw-Pro($G, $Pen, [double]$ox, [double]$oy) {
    $outer = Build-ProOuterPath $ox $oy
    $arcL  = Build-ProShoulderArc $false $ox $oy
    $arcR  = Build-ProShoulderArc $true  $ox $oy
    $G.DrawPath($Pen, $arcL.Path)
    $G.DrawPath($Pen, $arcR.Path)
    $G.DrawPath($Pen, $outer.Path)
    $G.DrawLine($Pen, [float](145.5+$ox), [float](216.0+$oy), [float](290.0+$ox), [float](413.0+$oy))
    $G.DrawLine($Pen, [float](801.5+$ox), [float](216.0+$oy), [float](657.0+$ox), [float](413.0+$oy))
    $G.DrawEllipse($Pen, [float](267.0-58.0+$ox), [float](199.0-58.0+$oy), 116, 116)
    $G.DrawEllipse($Pen, [float](267.0-41.0+$ox), [float](199.0-41.0+$oy), 82, 82)
    $G.DrawEllipse($Pen, [float](572.5-58.5+$ox), [float](302.8-58.5+$oy), 117, 117)
    $G.DrawEllipse($Pen, [float](572.5-41.5+$ox), [float](302.8-41.5+$oy), 83, 83)
    Draw-DPadPoly $G $Pen 358.5 304.0 56.5 20.0 $ox $oy
    foreach ($pt in @(@(670.5, 150.5), @(611.0, 201.3), @(728.0, 201.3), @(670.5, 252.5))) {
        $G.DrawEllipse($Pen, [float]($pt[0]-29.0+$ox), [float]($pt[1]-29.0+$oy), 58, 58)
    }
    $G.DrawEllipse($Pen, [float](381.0-15.0+$ox), [float](145.0-15.0+$oy), 30, 30)
    $G.DrawEllipse($Pen, [float](564.5-15.0+$ox), [float](144.8-15.0+$oy), 30, 30)
    $G.DrawRectangle($Pen, [float](420.0-13.0+$ox), [float](201.0-13.0+$oy), 26, 26)
    $G.DrawEllipse($Pen, [float](527.0-14.5+$ox), [float](200.0-14.5+$oy), 29, 29)
    $outer.Path.Dispose(); $arcL.Path.Dispose(); $arcR.Path.Dispose()
}

function Draw-VerticalLeftJoyCon($G, $Pen, [double]$ox, [double]$oy) {
    $x0 = 78.0 + $ox; $y0 = 671.0 + $oy; $W = 104.0; $H = 310.0
    $body = Build-JoyConBodyPath $x0 $y0 $W $H 57.0 55.0 $true
    $arc  = Build-JoyConShoulderArc $x0 $y0 $W $true
    $G.DrawPath($Pen, $arc.Path)
    $G.DrawPath($Pen, $body.Path)
    $G.DrawRectangle($Pen, [float](156.0+$ox), [float](699.0+$oy), 19, 9)
    $G.DrawEllipse($Pen, [float](134.0-25.5+$ox), [float](749.0-25.5+$oy), 51, 51)
    foreach ($pt in @(@(134.5, 810.5), @(110.0, 835.0), @(158.0, 835.0), @(134.5, 857.5))) {
        $G.DrawEllipse($Pen, [float]($pt[0]-12.0+$ox), [float]($pt[1]-12.0+$oy), 24, 24)
    }
    $G.DrawRectangle($Pen, [float](150.5-11.0+$ox), [float](893.0-11.0+$oy), 22, 22)
    $body.Path.Dispose(); $arc.Path.Dispose()
}

function Draw-VerticalRightJoyCon($G, $Pen, $PenInner, [double]$ox, [double]$oy) {
    $x0 = 236.0 + $ox; $y0 = 671.0 + $oy; $W = 104.0; $H = 310.0
    $body = Build-JoyConBodyPath $x0 $y0 $W $H 57.0 55.0 $false
    $arc  = Build-JoyConShoulderArc $x0 $y0 $W $false
    $G.DrawPath($Pen, $arc.Path)
    $G.DrawPath($Pen, $body.Path)
    $G.DrawLine($Pen, [float](245.5+$ox), [float](703.5+$oy), [float](261.5+$ox), [float](703.5+$oy))
    $G.DrawLine($Pen, [float](253.5+$ox), [float](695.5+$oy), [float](253.5+$ox), [float](711.5+$oy))
    foreach ($pt in @(@(284.0, 728.0), @(260.5, 750.0), @(307.5, 750.0), @(284.0, 772.5))) {
        $G.DrawEllipse($Pen, [float]($pt[0]-12.0+$ox), [float]($pt[1]-12.0+$oy), 24, 24)
    }
    $G.DrawEllipse($Pen, [float](284.0-25.5+$ox), [float](837.0-25.5+$oy), 51, 51)
    $G.DrawEllipse($Pen, [float](266.5-14.0+$ox), [float](893.5-14.0+$oy), 28, 28)
    $G.DrawEllipse($PenInner, [float](266.5-6.2+$ox), [float](893.5-6.2+$oy), 12.4, 12.4)
    $body.Path.Dispose(); $arc.Path.Dispose()
}

function Draw-HorizRightJoyCon($G, $Pen, $PenInner, [double]$dx, [double]$dy) {
    $st = $G.Save()
    $G.TranslateTransform([float]($dx + 310.0), [float]$dy)
    $G.RotateTransform(90.0)
    Draw-VerticalRightJoyCon $G $Pen $PenInner (-236.0) (-671.0)
    $G.Restore($st)
}

function Draw-HorizLeftJoyCon($G, $Pen, [double]$dx, [double]$dy) {
    $st = $G.Save()
    $G.TranslateTransform([float]$dx, [float]($dy + 104.0))
    $G.RotateTransform(-90.0)
    Draw-VerticalLeftJoyCon $G $Pen (-78.0) (-671.0)
    $G.Restore($st)
}

# ==============================================================================
# 1. Rasterize 8 hollow tintable PNGs at approved 14 / 9 / 7 / 5.85 stroke weights
# ==============================================================================
# Pro Controller: src 764x539 -> dst 204x144 (stroke 14.0)
$c = New-ScaledCanvas 764.0 539.0 204 144
$p = New-WhitePen 14.0
Draw-Pro $c.G $p (-92.0) (-34.0)
$p.Dispose()
Save-LayerPng $c "pro_outline.png"

# Paired Vertical Joy-Con: src 284x337 -> dst 121x144 (stroke 9.0, Home inner 5.85)
$c = New-ScaledCanvas 284.0 337.0 121 144
$p = New-WhitePen 9.0
Draw-VerticalLeftJoyCon $c.G $p (-68.0) (-657.0)
$p.Dispose()
Save-LayerPng $c "pair_left_outline.png"

$c = New-ScaledCanvas 284.0 337.0 121 144
$p = New-WhitePen 9.0; $pIn = New-WhitePen 5.85
Draw-VerticalRightJoyCon $c.G $p $pIn (-68.0) (-657.0)
$p.Dispose(); $pIn.Dispose()
Save-LayerPng $c "pair_right_outline.png"

# Horizontal Left & Right Joy-Con: src 336x126 -> dst 192x72 (stroke 9.0, Home inner 5.85)
$c = New-ScaledCanvas 336.0 126.0 192 72
$p = New-WhitePen 9.0
Draw-HorizLeftJoyCon $c.G $p 13.0 10.0
$p.Dispose()
Save-LayerPng $c "horiz_left_outline.png"

$c = New-ScaledCanvas 336.0 126.0 192 72
$p = New-WhitePen 9.0; $pIn = New-WhitePen 5.85
Draw-HorizRightJoyCon $c.G $p $pIn 13.0 10.0
$p.Dispose(); $pIn.Dispose()
Save-LayerPng $c "horiz_right_outline.png"

# Handheld Mode: src 764x336 -> dst 327x144 (stroke 9.0, bezels/bump 7.0, Home inner 5.85)
$c = New-ScaledCanvas 764.0 336.0 327 144
$pBody = New-WhitePen 9.0; $pBezel = New-WhitePen 7.0
$c.G.DrawLine($pBody, [float](204.0-83.0), [float](1149.0-1132.0), [float](724.0-83.0), [float](1149.0-1132.0))
$c.G.DrawLine($pBody, [float](197.0-83.0), [float](1456.0-1132.0), [float](731.0-83.0), [float](1456.0-1132.0))
$c.G.DrawLine($pBezel, [float](276.0-83.0), [float](1145.5-1132.0), [float](329.0-83.0), [float](1145.5-1132.0))
$c.G.DrawRectangle($pBezel, [float](211.0-83.0), [float](1158.0-1132.0), 507, 289)
$c.G.DrawRectangle($pBezel, [float](227.0-83.0), [float](1169.0-1132.0), 474, 268)
$pBody.Dispose(); $pBezel.Dispose()
Save-LayerPng $c "handheld_tablet_outline.png"

$c = New-ScaledCanvas 764.0 336.0 327 144
$p = New-WhitePen 9.0
Draw-VerticalLeftJoyCon $c.G $p (15.0 - 83.0) (475.0 - 1132.0)
$p.Dispose()
Save-LayerPng $c "handheld_left_outline.png"

$c = New-ScaledCanvas 764.0 336.0 327 144
$p = New-WhitePen 9.0; $pIn = New-WhitePen 5.85
Draw-VerticalRightJoyCon $c.G $p $pIn (495.0 - 83.0) (475.0 - 1132.0)
$p.Dispose(); $pIn.Dispose()
Save-LayerPng $c "handheld_right_outline.png"

# ==============================================================================
# 2. Emit 5 matching traced SVGs in extras/controller-vectors/ (outside RomFS)
# ==============================================================================
$po = Build-ProOuterPath (-92.0) (-34.0)
$paL = Build-ProShoulderArc $false (-92.0) (-34.0)
$paR = Build-ProShoulderArc $true  (-92.0) (-34.0)
$svgPro = @"
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 764 539" fill="none" stroke="currentColor" stroke-width="14.0" stroke-linecap="round" stroke-linejoin="round">
  <path d="$($paL.SvgD)"/>
  <path d="$($paR.SvgD)"/>
  <path d="$($po.SvgD)"/>
  <line x1="53.5" y1="182.0" x2="198.0" y2="379.0"/>
  <line x1="709.5" y1="182.0" x2="565.0" y2="379.0"/>
  <circle cx="175.0" cy="165.0" r="58.0"/>
  <circle cx="175.0" cy="165.0" r="41.0"/>
  <circle cx="480.5" cy="268.8" r="58.5"/>
  <circle cx="480.5" cy="268.8" r="41.5"/>
  <polygon points="246.5,213.5 286.5,213.5 286.5,250.0 323.0,250.0 323.0,290.0 286.5,290.0 286.5,326.5 246.5,326.5 246.5,290.0 210.0,290.0 210.0,250.0 246.5,250.0"/>
  <circle cx="578.5" cy="116.5" r="29.0"/>
  <circle cx="519.0" cy="167.3" r="29.0"/>
  <circle cx="636.0" cy="167.3" r="29.0"/>
  <circle cx="578.5" cy="218.5" r="29.0"/>
  <circle cx="289.0" cy="111.0" r="15.0"/>
  <circle cx="472.5" cy="110.8" r="15.0"/>
  <rect x="315.0" y="154.0" width="26.0" height="26.0"/>
  <circle cx="435.0" cy="166.0" r="14.5"/>
</svg>
"@
$po.Path.Dispose(); $paL.Path.Dispose(); $paR.Path.Dispose()

$jlB = Build-JoyConBodyPath 10.0 14.0 104.0 310.0 57.0 55.0 $true
$jlA = Build-JoyConShoulderArc 10.0 14.0 104.0 $true
$jrB = Build-JoyConBodyPath 168.0 14.0 104.0 310.0 57.0 55.0 $false
$jrA = Build-JoyConShoulderArc 168.0 14.0 104.0 $false
$svgPair = @"
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 284 337" fill="none" stroke="currentColor" stroke-width="9.0" stroke-linecap="round" stroke-linejoin="round">
  <g id="joycon-left">
    <path d="$($jlA.SvgD)"/>
    <path d="$($jlB.SvgD)"/>
    <rect x="88.0" y="42.0" width="19.0" height="9.0"/>
    <circle cx="66.0" cy="92.0" r="25.5"/>
    <circle cx="66.5" cy="153.5" r="12.0"/>
    <circle cx="42.0" cy="178.0" r="12.0"/>
    <circle cx="90.0" cy="178.0" r="12.0"/>
    <circle cx="66.5" cy="200.5" r="12.0"/>
    <rect x="71.5" y="225.0" width="22.0" height="22.0"/>
  </g>
  <g id="joycon-right">
    <path d="$($jrA.SvgD)"/>
    <path d="$($jrB.SvgD)"/>
    <path d="M 177.5 46.5 H 193.5 M 185.5 38.5 V 54.5"/>
    <circle cx="216.0" cy="71.0" r="12.0"/>
    <circle cx="192.5" cy="93.0" r="12.0"/>
    <circle cx="239.5" cy="93.0" r="12.0"/>
    <circle cx="216.0" cy="115.5" r="12.0"/>
    <circle cx="216.0" cy="180.0" r="25.5"/>
    <circle cx="198.5" cy="236.5" r="14.0"/>
    <circle cx="198.5" cy="236.5" r="6.2" stroke-width="5.85"/>
  </g>
</svg>
"@

$jrLocB = Build-JoyConBodyPath 0.0 0.0 104.0 310.0 57.0 55.0 $false
$jrLocA = Build-JoyConShoulderArc 0.0 0.0 104.0 $false
$svgHorizR = @"
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 336 126" fill="none" stroke="currentColor" stroke-width="9.0" stroke-linecap="round" stroke-linejoin="round">
  <g transform="translate(323.0, 10.0) rotate(90)">
    <path d="$($jrLocA.SvgD)"/>
    <path d="$($jrLocB.SvgD)"/>
    <path d="M 9.5 32.5 H 25.5 M 17.5 24.5 V 40.5"/>
    <circle cx="48.0" cy="57.0" r="12.0"/>
    <circle cx="24.5" cy="79.0" r="12.0"/>
    <circle cx="71.5" cy="79.0" r="12.0"/>
    <circle cx="48.0" cy="101.5" r="12.0"/>
    <circle cx="48.0" cy="166.0" r="25.5"/>
    <circle cx="30.5" cy="222.5" r="14.0"/>
    <circle cx="30.5" cy="222.5" r="6.2" stroke-width="5.85"/>
  </g>
</svg>
"@

$jlLocB = Build-JoyConBodyPath 0.0 0.0 104.0 310.0 57.0 55.0 $true
$jlLocA = Build-JoyConShoulderArc 0.0 0.0 104.0 $true
$svgHorizL = @"
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 336 126" fill="none" stroke="currentColor" stroke-width="9.0" stroke-linecap="round" stroke-linejoin="round">
  <g transform="translate(13.0, 114.0) rotate(-90)">
    <path d="$($jlLocA.SvgD)"/>
    <path d="$($jlLocB.SvgD)"/>
    <rect x="78.0" y="28.0" width="19.0" height="9.0"/>
    <circle cx="56.0" cy="78.0" r="25.5"/>
    <circle cx="56.5" cy="139.5" r="12.0"/>
    <circle cx="32.0" cy="164.0" r="12.0"/>
    <circle cx="80.0" cy="164.0" r="12.0"/>
    <circle cx="56.5" cy="186.5" r="12.0"/>
    <rect x="61.5" y="211.0" width="22.0" height="22.0"/>
  </g>
</svg>
"@

$hhJL = Build-JoyConBodyPath 10.0 14.0 104.0 310.0 57.0 55.0 $true
$hhJA = Build-JoyConShoulderArc 10.0 14.0 104.0 $true
$hhJR = Build-JoyConBodyPath 648.0 14.0 104.0 310.0 57.0 55.0 $false
$hhJRA = Build-JoyConShoulderArc 648.0 14.0 104.0 $false
$svgHH = @"
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 764 336" fill="none" stroke="currentColor" stroke-width="9.0" stroke-linecap="round" stroke-linejoin="round">
  <g id="tablet">
    <line x1="121.0" y1="17.0" x2="641.0" y2="17.0"/>
    <line x1="114.0" y1="324.0" x2="648.0" y2="324.0"/>
    <line x1="193.0" y1="13.5" x2="246.0" y2="13.5" stroke-width="7.0"/>
    <rect x="128.0" y="26.0" width="507.0" height="289.0" stroke-width="7.0"/>
    <rect x="144.0" y="37.0" width="474.0" height="268.0" stroke-width="7.0"/>
  </g>
  <g id="joycon-left">
    <path d="$($hhJA.SvgD)"/>
    <path d="$($hhJL.SvgD)"/>
    <rect x="88.0" y="42.0" width="19.0" height="9.0"/>
    <circle cx="66.0" cy="92.0" r="25.5"/>
    <circle cx="66.5" cy="153.5" r="12.0"/>
    <circle cx="42.0" cy="178.0" r="12.0"/>
    <circle cx="90.0" cy="178.0" r="12.0"/>
    <circle cx="66.5" cy="200.5" r="12.0"/>
    <rect x="71.5" y="225.0" width="22.0" height="22.0"/>
  </g>
  <g id="joycon-right">
    <path d="$($hhJRA.SvgD)"/>
    <path d="$($hhJR.SvgD)"/>
    <path d="M 657.5 46.5 H 673.5 M 665.5 38.5 V 54.5"/>
    <circle cx="696.0" cy="71.0" r="12.0"/>
    <circle cx="672.5" cy="93.0" r="12.0"/>
    <circle cx="719.5" cy="93.0" r="12.0"/>
    <circle cx="696.0" cy="115.5" r="12.0"/>
    <circle cx="696.0" cy="180.0" r="25.5"/>
    <circle cx="678.5" cy="236.5" r="14.0"/>
    <circle cx="678.5" cy="236.5" r="6.2" stroke-width="5.85"/>
  </g>
</svg>
"@

Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_pro.svg") $svgPro
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_pair.svg") $svgPair
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_horiz_right.svg") $svgHorizR
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_horiz_left.svg") $svgHorizL
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_handheld.svg") $svgHH

foreach ($d in @($jlB,$jlA,$jrB,$jrA,$jrLocB,$jrLocA,$jlLocB,$jlLocA,$hhJL,$hhJA,$hhJR,$hhJRA)) { $d.Path.Dispose() }

# ==============================================================================
# 3. Optional final preview contact sheet across all 3 themes
# ==============================================================================
if ($PreviewPath -ne "") {
    function Draw-TintedPng($G, [string]$FileName, [float]$X, [float]$Y, [float]$W, [float]$H, $Color) {
        $img = [System.Drawing.Image]::FromFile((Join-Path $OutPngDir $FileName))
        $cm = New-Object System.Drawing.Imaging.ColorMatrix
        $cm.Matrix00 = $Color.R / 255.0
        $cm.Matrix11 = $Color.G / 255.0
        $cm.Matrix22 = $Color.B / 255.0
        $cm.Matrix33 = $Color.A / 255.0
        $ia = New-Object System.Drawing.Imaging.ImageAttributes
        $ia.SetColorMatrix($cm)
        $dest = New-Object System.Drawing.Rectangle ([int][Math]::Round($X)), ([int][Math]::Round($Y)), ([int][Math]::Round($W)), ([int][Math]::Round($H))
        $G.DrawImage($img, $dest, 0, 0, $img.Width, $img.Height, [System.Drawing.GraphicsUnit]::Pixel, $ia)
        $ia.Dispose()
        $img.Dispose()
    }

    $pw = 1360; $ph = 840
    $pbmp = New-Object System.Drawing.Bitmap $pw, $ph
    $pg = [System.Drawing.Graphics]::FromImage($pbmp)
    $pg.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $pg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic

    $themes = @(
        @{ Name = "Dark OLED (#0B0F17)"; Bg = [System.Drawing.Color]::FromArgb(255, 11, 15, 23); Neutral = [System.Drawing.Color]::FromArgb(255, 232, 240, 252); Yellow = [System.Drawing.Color]::FromArgb(255, 230, 255, 0); },
        @{ Name = "Light Grey (#D8DDE5)"; Bg = [System.Drawing.Color]::FromArgb(255, 216, 221, 229); Neutral = [System.Drawing.Color]::FromArgb(255, 26, 36, 54); Yellow = [System.Drawing.Color]::FromArgb(255, 121, 134, 0); },
        @{ Name = "30th Anniversary (#C9CAC4)"; Bg = [System.Drawing.Color]::FromArgb(255, 201, 202, 196); Neutral = [System.Drawing.Color]::FromArgb(255, 26, 36, 54); Yellow = [System.Drawing.Color]::FromArgb(255, 121, 134, 0); }
    )
    $neonBlue = [System.Drawing.Color]::FromArgb(255, 10, 185, 230)
    $neonRed  = [System.Drawing.Color]::FromArgb(255, 255, 60, 40)
    $font = New-Object System.Drawing.Font "Segoe UI", 13, ([System.Drawing.FontStyle]::Bold)
    $fontSm = New-Object System.Drawing.Font "Segoe UI", 11

    for ($ti = 0; $ti -lt 3; $ti++) {
        $t = $themes[$ti]
        $y0 = $ti * 280
        $br = New-Object System.Drawing.SolidBrush $t.Bg
        $tbr = New-Object System.Drawing.SolidBrush $t.Neutral
        $pg.FillRectangle($br, 0, $y0, $pw, 280)
        $pg.DrawString("$($t.Name)  —  Traced PNGs (14 / 9 / 7 / 5.85) | Top: 4x | Bottom: 1x 720p (34px)", $font, $tbr, 24, ($y0 + 12))

        $zy = $y0 + 48
        Draw-TintedPng $pg "pro_outline.png" 28 $zy 192.8 136 $t.Neutral
        Draw-TintedPng $pg "pair_left_outline.png" 248 $zy 114.8 136 $neonBlue
        Draw-TintedPng $pg "pair_right_outline.png" 248 $zy 114.8 136 $neonRed
        Draw-TintedPng $pg "horiz_left_outline.png" 398 ($zy + 33) 186.8 70 $neonBlue
        Draw-TintedPng $pg "horiz_right_outline.png" 614 ($zy + 33) 186.8 70 $t.Yellow
        Draw-TintedPng $pg "handheld_tablet_outline.png" 838 $zy 309.2 136 $t.Neutral
        Draw-TintedPng $pg "handheld_left_outline.png" 838 $zy 309.2 136 $neonBlue
        Draw-TintedPng $pg "handheld_right_outline.png" 838 $zy 309.2 136 $neonRed

        $ay = $y0 + 214
        $pg.DrawString("1x 720p:", $fontSm, $tbr, 24, ($ay + 7))
        Draw-TintedPng $pg "pro_outline.png" 98 $ay 48.2 34 $t.Neutral
        $pg.DrawString("1", $fontSm, $tbr, 153, ($ay + 7))
        Draw-TintedPng $pg "pair_left_outline.png" 188 $ay 28.7 34 $neonBlue
        Draw-TintedPng $pg "pair_right_outline.png" 188 $ay 28.7 34 $neonRed
        $pg.DrawString("2", $fontSm, $tbr, 224, ($ay + 7))
        Draw-TintedPng $pg "horiz_left_outline.png" 260 ($ay + 8) 46.7 17.5 $neonBlue
        $pg.DrawString("3", $fontSm, $tbr, 314, ($ay + 7))
        Draw-TintedPng $pg "horiz_right_outline.png" 348 ($ay + 8) 46.7 17.5 $t.Yellow
        $pg.DrawString("4", $fontSm, $tbr, 402, ($ay + 7))
        Draw-TintedPng $pg "handheld_tablet_outline.png" 440 $ay 77.3 34 $t.Neutral
        Draw-TintedPng $pg "handheld_left_outline.png" 440 $ay 77.3 34 $neonBlue
        Draw-TintedPng $pg "handheld_right_outline.png" 440 $ay 77.3 34 $neonRed
        $pg.DrawString("1", $fontSm, $tbr, 524, ($ay + 7))
        Draw-TintedPng $pg "handheld_tablet_outline.png" 568 $ay 77.3 34 $t.Neutral
        Draw-TintedPng $pg "handheld_left_outline.png" 568 $ay 77.3 34 $t.Neutral
        Draw-TintedPng $pg "handheld_right_outline.png" 568 $ay 77.3 34 $t.Neutral
        $pg.DrawString("1 (Neutral)", $fontSm, $tbr, 652, ($ay + 7))

        $br.Dispose(); $tbr.Dispose()
    }
    $font.Dispose(); $fontSm.Dispose()
    $pg.Dispose()
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $PreviewPath) | Out-Null
    $pbmp.Save($PreviewPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $pbmp.Dispose()
}

Write-Output "Generated 8 traced hollow outline PNGs (14/9/7/5.85) + 5 reference SVGs."
Get-ChildItem $OutPngDir | Sort-Object Name | Select-Object Name, Length
