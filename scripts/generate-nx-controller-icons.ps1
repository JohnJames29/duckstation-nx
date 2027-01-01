# SPDX-License-Identifier: GPL-3.0-or-later
# Direct vector trace rasterizer for the approved Nintendo Switch controller outlines.
# Renders the EXACT approved traced geometry & 14 / 9 / 7 / 5.85 stroke weights
# (zero geometry, proportion, transparency, or color redesign) into 16 exact 1:1
# pixel-matched hollow outline PNGs:
#   - 8x supersampled analytical alpha -> exact 8x8 box area-average downsample
#   - RGB = (255, 255, 255) on EVERY pixel including A=0 (zero black-edge bleed)
#   - Native 720p handheld set (*_720.png) and 1080p docked set (*_1080.png)

param(
    [string]$PreviewPath = ""
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$dsCode = @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class ControllerAA {
    // Exact 8x8 box area-average alpha downsample onto pure-white RGB (including A=0 pixels).
    public static void SaveBoxDownsample8x(Bitmap hiBmp, int dstW, int dstH, string outPath) {
        const int SS = 8;
        int srcW = hiBmp.Width, srcH = hiBmp.Height;
        if (srcW != dstW * SS || srcH != dstH * SS)
            throw new ArgumentException(String.Format("Expected {0}x{1}, got {2}x{3}", dstW*SS, dstH*SS, srcW, srcH));

        var sbd = hiBmp.LockBits(new Rectangle(0, 0, srcW, srcH), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        byte[] sbuf = new byte[Math.Abs(sbd.Stride) * srcH];
        Marshal.Copy(sbd.Scan0, sbuf, 0, sbuf.Length);
        int sStride = Math.Abs(sbd.Stride);
        hiBmp.UnlockBits(sbd);

        using (var dst = new Bitmap(dstW, dstH, PixelFormat.Format32bppArgb)) {
            var dbd = dst.LockBits(new Rectangle(0, 0, dstW, dstH), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            int dStride = Math.Abs(dbd.Stride);
            byte[] dbuf = new byte[dStride * dstH];

            for (int y = 0; y < dstH; y++) {
                int sy0 = y * SS;
                int dRow = y * dStride;
                for (int x = 0; x < dstW; x++) {
                    int sx0 = x * SS;
                    int sumA = 0;
                    for (int dy = 0; dy < SS; dy++) {
                        int sRow = (sy0 + dy) * sStride + sx0 * 4 + 3;
                        for (int dx = 0; dx < SS; dx++)
                            sumA += sbuf[sRow + dx * 4];
                    }
                    int avgA = (sumA + 32) / 64;
                    if (avgA > 255) avgA = 255;
                    int o = dRow + x * 4;
                    // Pure white on EVERY pixel including A=0 so GPU bilinear filtering never bleeds black.
                    dbuf[o + 0] = 255; // B
                    dbuf[o + 1] = 255; // G
                    dbuf[o + 2] = 255; // R
                    dbuf[o + 3] = (byte)avgA;
                }
            }
            Marshal.Copy(dbuf, 0, dbd.Scan0, dbuf.Length);
            dst.UnlockBits(dbd);
            dst.Save(outPath, ImageFormat.Png);
        }

        // Verify PNG encoder kept RGB=(255,255,255) on A=0 pixels.
        using (var check = new Bitmap(outPath)) {
            var cbd = check.LockBits(new Rectangle(0, 0, check.Width, check.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            byte[] cbuf = new byte[Math.Abs(cbd.Stride) * check.Height];
            Marshal.Copy(cbd.Scan0, cbuf, 0, cbuf.Length);
            check.UnlockBits(cbd);
            int zeroChecked = 0, zeroWhite = 0;
            for (int i = 0; i < cbuf.Length; i += 4) {
                if (cbuf[i + 3] == 0) {
                    zeroChecked++;
                    if (cbuf[i] == 255 && cbuf[i + 1] == 255 && cbuf[i + 2] == 255)
                        zeroWhite++;
                }
            }
            if (zeroChecked > 0 && zeroWhite != zeroChecked)
                Console.WriteLine(String.Format("WARN {0}: {1}/{2} A=0 pixels preserved RGB=255", System.IO.Path.GetFileName(outPath), zeroWhite, zeroChecked));
        }
    }
}
'@
Add-Type -TypeDefinition $dsCode -ReferencedAssemblies System.Drawing

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot  = Split-Path -Parent $ScriptDir
$OutPngDir = Join-Path $RepoRoot "data\resources\nx\controllers"

New-Item -ItemType Directory -Force -Path $OutPngDir | Out-Null

# Remove legacy / prior single-res PNGs
Get-ChildItem $OutPngDir -File | Where-Object {
    $_.Name -like "ctrl_*.png" -or $_.Name -like "*_body.png" -or $_.Name -like "*_lines.png" -or
    ($_.Name -like "*_outline.png" -and $_.Name -notlike "*_720.png" -and $_.Name -notlike "*_1080.png")
} | Remove-Item -Force

function MirrorX([double]$x, [double]$mid) { return (2.0 * $mid - $x) }

function New-WhitePen([float]$Width) {
    $p = New-Object System.Drawing.Pen ([System.Drawing.Color]::White), $Width
    $p.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $p.EndCap   = [System.Drawing.Drawing2D.LineCap]::Round
    $p.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    return $p
}

$SS = 8 # 8x8 = 64 analytical sub-pixels per output texel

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
    $outPath = Join-Path $OutPngDir $Name
    [ControllerAA]::SaveBoxDownsample8x($Canvas.Bmp, $Canvas.DstW, $Canvas.DstH, $outPath)
    $Canvas.Bmp.Dispose()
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
    foreach ($s in $segsLeft) {
        $gp.AddBezier([float]($s[0]+$ox), [float]($s[1]+$oy), [float]($s[2]+$ox), [float]($s[3]+$oy),
                      [float]($s[4]+$ox), [float]($s[5]+$oy), [float]($s[6]+$ox), [float]($s[7]+$oy))
    }
    for ($i = $segsLeft.Count - 1; $i -ge 0; $i--) {
        $s = $segsLeft[$i]
        $gp.AddBezier([float]((MirrorX $s[6] $mid)+$ox), [float]($s[7]+$oy),
                      [float]((MirrorX $s[4] $mid)+$ox), [float]($s[5]+$oy),
                      [float]((MirrorX $s[2] $mid)+$ox), [float]($s[3]+$oy),
                      [float]((MirrorX $s[0] $mid)+$ox), [float]($s[1]+$oy))
    }
    $gp.CloseFigure()
    return $gp
}

function Build-ProShoulderArc([bool]$IsRight, [double]$ox, [double]$oy) {
    $mid = 473.5
    $pts = @(
        @(185.0, 106.0, 200.0, 74.0,  228.0, 56.0,  268.0, 49.0),
        @(268.0, 49.0,  302.0, 43.0,  334.0, 44.0,  358.0, 56.5)
    )
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.StartFigure()
    foreach ($s in $pts) {
        $x0 = $s[0]; $x1 = $s[2]; $x2 = $s[4]; $x3 = $s[6]
        if ($IsRight) {
            $x0 = MirrorX $x0 $mid; $x1 = MirrorX $x1 $mid; $x2 = MirrorX $x2 $mid; $x3 = MirrorX $x3 $mid
        }
        $gp.AddBezier([float]($x0+$ox), [float]($s[1]+$oy), [float]($x1+$ox), [float]($s[3]+$oy),
                      [float]($x2+$ox), [float]($s[5]+$oy), [float]($x3+$ox), [float]($s[7]+$oy))
    }
    return $gp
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
    } else {
        $gp.AddLine([float]$x0, [float]$y0, [float]($x1-$rt), [float]$y0)
        $gp.AddBezier([float]($x1-$rt), [float]$y0, [float]($x1-$rt+$rt*$k), [float]$y0, [float]$x1, [float]($y0+$rt-$rt*$k), [float]$x1, [float]($y0+$rt))
        $gp.AddLine([float]$x1, [float]($y0+$rt), [float]$x1, [float]($y1-$rb))
        $gp.AddBezier([float]$x1, [float]($y1-$rb), [float]$x1, [float]($y1-$rb+$rb*$k), [float]($x1-$rb+$rb*$k), [float]$y1, [float]($x1-$rb), [float]$y1)
        $gp.AddLine([float]($x1-$rb), [float]$y1, [float]$x0, [float]$y1)
        $gp.AddLine([float]$x0, [float]$y1, [float]$x0, [float]$y0)
    }
    $gp.CloseFigure()
    return $gp
}

function Build-JoyConShoulderArc([double]$x0, [double]$y0, [double]$W, [bool]$IsLeft) {
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.StartFigure()
    if ($IsLeft) {
        $gp.AddBezier([float]($x0+17), [float]($y0+14), [float]($x0+36), [float]($y0-4), [float]($x0+68), [float]($y0-8), [float]($x0+96), [float]$y0)
    } else {
        $x1 = $x0 + $W
        $gp.AddBezier([float]($x1-17), [float]($y0+14), [float]($x1-36), [float]($y0-4), [float]($x1-68), [float]($y0-8), [float]($x1-96), [float]$y0)
    }
    return $gp
}

function Draw-Pro($G, $Pen, [double]$ox, [double]$oy) {
    $outer = Build-ProOuterPath $ox $oy
    $arcL  = Build-ProShoulderArc $false $ox $oy
    $arcR  = Build-ProShoulderArc $true  $ox $oy
    $G.DrawPath($Pen, $arcL)
    $G.DrawPath($Pen, $arcR)
    $G.DrawPath($Pen, $outer)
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
    $outer.Dispose(); $arcL.Dispose(); $arcR.Dispose()
}

function Draw-VerticalLeftJoyCon($G, $Pen, [double]$ox, [double]$oy) {
    $x0 = 78.0 + $ox; $y0 = 671.0 + $oy; $W = 104.0; $H = 310.0
    $body = Build-JoyConBodyPath $x0 $y0 $W $H 57.0 55.0 $true
    $arc  = Build-JoyConShoulderArc $x0 $y0 $W $true
    $G.DrawPath($Pen, $arc)
    $G.DrawPath($Pen, $body)
    $G.DrawRectangle($Pen, [float](156.0+$ox), [float](699.0+$oy), 19, 9)
    $G.DrawEllipse($Pen, [float](134.0-25.5+$ox), [float](749.0-25.5+$oy), 51, 51)
    foreach ($pt in @(@(134.5, 810.5), @(110.0, 835.0), @(158.0, 835.0), @(134.5, 857.5))) {
        $G.DrawEllipse($Pen, [float]($pt[0]-12.0+$ox), [float]($pt[1]-12.0+$oy), 24, 24)
    }
    $G.DrawRectangle($Pen, [float](150.5-11.0+$ox), [float](893.0-11.0+$oy), 22, 22)
    $body.Dispose(); $arc.Dispose()
}

function Draw-VerticalRightJoyCon($G, $Pen, $PenInner, [double]$ox, [double]$oy) {
    $x0 = 236.0 + $ox; $y0 = 671.0 + $oy; $W = 104.0; $H = 310.0
    $body = Build-JoyConBodyPath $x0 $y0 $W $H 57.0 55.0 $false
    $arc  = Build-JoyConShoulderArc $x0 $y0 $W $false
    $G.DrawPath($Pen, $arc)
    $G.DrawPath($Pen, $body)
    $G.DrawLine($Pen, [float](245.5+$ox), [float](703.5+$oy), [float](261.5+$ox), [float](703.5+$oy))
    $G.DrawLine($Pen, [float](253.5+$ox), [float](695.5+$oy), [float](253.5+$ox), [float](711.5+$oy))
    foreach ($pt in @(@(284.0, 728.0), @(260.5, 750.0), @(307.5, 750.0), @(284.0, 772.5))) {
        $G.DrawEllipse($Pen, [float]($pt[0]-12.0+$ox), [float]($pt[1]-12.0+$oy), 24, 24)
    }
    $G.DrawEllipse($Pen, [float](284.0-25.5+$ox), [float](837.0-25.5+$oy), 51, 51)
    $G.DrawEllipse($Pen, [float](266.5-14.0+$ox), [float](893.5-14.0+$oy), 28, 28)
    $G.DrawEllipse($PenInner, [float](266.5-6.2+$ox), [float](893.5-6.2+$oy), 12.4, 12.4)
    $body.Dispose(); $arc.Dispose()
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
# Render exact 1:1 720p and 1080p PNG sets (8x8 box area-averaged AA, white A=0)
# ==============================================================================
$tiers = @(
    @{ Suffix = "720";  Pro = @(48, 34); Pair = @(29, 34); Horiz = @(47, 18); HH = @(77, 34) },
    @{ Suffix = "1080"; Pro = @(72, 51); Pair = @(43, 51); Horiz = @(70, 26); HH = @(116, 51) }
)

foreach ($tier in $tiers) {
    $suf = $tier.Suffix

    # Pro Controller (764x539, stroke 14.0)
    $c = New-ScaledCanvas 764.0 539.0 $tier.Pro[0] $tier.Pro[1]
    $p = New-WhitePen 14.0
    Draw-Pro $c.G $p (-92.0) (-34.0)
    $p.Dispose()
    Save-LayerPng $c "pro_outline_$suf.png"

    # Paired Vertical Joy-Con (284x337, stroke 9.0, Home inner 5.85)
    $c = New-ScaledCanvas 284.0 337.0 $tier.Pair[0] $tier.Pair[1]
    $p = New-WhitePen 9.0
    Draw-VerticalLeftJoyCon $c.G $p (-68.0) (-657.0)
    $p.Dispose()
    Save-LayerPng $c "pair_left_outline_$suf.png"

    $c = New-ScaledCanvas 284.0 337.0 $tier.Pair[0] $tier.Pair[1]
    $p = New-WhitePen 9.0; $pIn = New-WhitePen 5.85
    Draw-VerticalRightJoyCon $c.G $p $pIn (-68.0) (-657.0)
    $p.Dispose(); $pIn.Dispose()
    Save-LayerPng $c "pair_right_outline_$suf.png"

    # Horizontal Left & Right Joy-Con (336x126, stroke 9.0, Home inner 5.85)
    $c = New-ScaledCanvas 336.0 126.0 $tier.Horiz[0] $tier.Horiz[1]
    $p = New-WhitePen 9.0
    Draw-HorizLeftJoyCon $c.G $p 13.0 10.0
    $p.Dispose()
    Save-LayerPng $c "horiz_left_outline_$suf.png"

    $c = New-ScaledCanvas 336.0 126.0 $tier.Horiz[0] $tier.Horiz[1]
    $p = New-WhitePen 9.0; $pIn = New-WhitePen 5.85
    Draw-HorizRightJoyCon $c.G $p $pIn 13.0 10.0
    $p.Dispose(); $pIn.Dispose()
    Save-LayerPng $c "horiz_right_outline_$suf.png"

    # Handheld Mode (764x336, stroke 9.0, nested bezels & bump 7.0, Home inner 5.85)
    $c = New-ScaledCanvas 764.0 336.0 $tier.HH[0] $tier.HH[1]
    $pBody = New-WhitePen 9.0; $pBezel = New-WhitePen 7.0
    $c.G.DrawLine($pBody, [float](204.0-83.0), [float](1149.0-1132.0), [float](724.0-83.0), [float](1149.0-1132.0))
    $c.G.DrawLine($pBody, [float](197.0-83.0), [float](1456.0-1132.0), [float](731.0-83.0), [float](1456.0-1132.0))
    $c.G.DrawLine($pBezel, [float](276.0-83.0), [float](1145.5-1132.0), [float](329.0-83.0), [float](1145.5-1132.0))
    $c.G.DrawRectangle($pBezel, [float](211.0-83.0), [float](1158.0-1132.0), 507, 289)
    $c.G.DrawRectangle($pBezel, [float](227.0-83.0), [float](1169.0-1132.0), 474, 268)
    $pBody.Dispose(); $pBezel.Dispose()
    Save-LayerPng $c "handheld_tablet_outline_$suf.png"

    $c = New-ScaledCanvas 764.0 336.0 $tier.HH[0] $tier.HH[1]
    $p = New-WhitePen 9.0
    Draw-VerticalLeftJoyCon $c.G $p (15.0 - 83.0) (475.0 - 1132.0)
    $p.Dispose()
    Save-LayerPng $c "handheld_left_outline_$suf.png"

    $c = New-ScaledCanvas 764.0 336.0 $tier.HH[0] $tier.HH[1]
    $p = New-WhitePen 9.0; $pIn = New-WhitePen 5.85
    Draw-VerticalRightJoyCon $c.G $p $pIn (495.0 - 83.0) (475.0 - 1132.0)
    $p.Dispose(); $pIn.Dispose()
    Save-LayerPng $c "handheld_right_outline_$suf.png"
}

# ==============================================================================
# Optional 1x + 5x nearest-neighbor AA preview across all 3 themes
# ==============================================================================
if ($PreviewPath -ne "") {
    function Draw-TintedNearest($G, [string]$FileName, [int]$X, [int]$Y, [int]$Zoom, $Color) {
        $img = [System.Drawing.Image]::FromFile((Join-Path $OutPngDir $FileName))
        $cm = New-Object System.Drawing.Imaging.ColorMatrix
        $cm.Matrix00 = $Color.R / 255.0
        $cm.Matrix11 = $Color.G / 255.0
        $cm.Matrix22 = $Color.B / 255.0
        $cm.Matrix33 = $Color.A / 255.0
        $ia = New-Object System.Drawing.Imaging.ImageAttributes
        $ia.SetColorMatrix($cm)
        $G.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
        $G.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
        $dest = New-Object System.Drawing.Rectangle $X, $Y, ($img.Width * $Zoom), ($img.Height * $Zoom)
        $G.DrawImage($img, $dest, 0, 0, $img.Width, $img.Height, [System.Drawing.GraphicsUnit]::Pixel, $ia)
        $ia.Dispose()
        $img.Dispose()
    }

    $pw = 1580; $ph = 1040
    $pbmp = New-Object System.Drawing.Bitmap $pw, $ph
    $pg = [System.Drawing.Graphics]::FromImage($pbmp)
    $pg.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::ClearTypeGridFit

    $themes = @(
        @{ Name = "Dark OLED (#0B0F17)"; Bg = [System.Drawing.Color]::FromArgb(255, 11, 15, 23); Neut = [System.Drawing.Color]::FromArgb(255, 232, 240, 252) },
        @{ Name = "Light Grey (#D8DDE5)"; Bg = [System.Drawing.Color]::FromArgb(255, 216, 221, 229); Neut = [System.Drawing.Color]::FromArgb(255, 26, 36, 54) },
        @{ Name = "30th Anniversary (#C9CAC4)"; Bg = [System.Drawing.Color]::FromArgb(255, 201, 202, 196); Neut = [System.Drawing.Color]::FromArgb(255, 26, 36, 54) }
    )
    $neonBlue = [System.Drawing.Color]::FromArgb(255, 10, 185, 230)
    $neonRed  = [System.Drawing.Color]::FromArgb(255, 255, 60, 40)
    $font = New-Object System.Drawing.Font "Segoe UI", 12, ([System.Drawing.FontStyle]::Bold)
    $fontSm = New-Object System.Drawing.Font "Segoe UI", 10

    for ($ti = 0; $ti -lt 3; $ti++) {
        $t = $themes[$ti]
        $y0 = $ti * 346
        $br = New-Object System.Drawing.SolidBrush $t.Bg
        $tbr = New-Object System.Drawing.SolidBrush $t.Neut
        $pg.FillRectangle($br, 0, $y0, $pw, 346)
        $pg.DrawString("$($t.Name)  —  Exact 8x8 Box-AA 1:1 PNGs (RGB=255 everywhere incl. A=0)", $font, $tbr, 20, ($y0 + 10))

        # 720p 1x row
        $pg.DrawString("720p 1x:", $fontSm, $tbr, 20, ($y0 + 48))
        Draw-TintedNearest $pg "pro_outline_720.png" 95 ($y0 + 40) 1 $t.Neut
        Draw-TintedNearest $pg "pair_left_outline_720.png" 165 ($y0 + 40) 1 $neonBlue
        Draw-TintedNearest $pg "pair_right_outline_720.png" 165 ($y0 + 40) 1 $neonRed
        Draw-TintedNearest $pg "horiz_left_outline_720.png" 216 ($y0 + 48) 1 $neonBlue
        Draw-TintedNearest $pg "horiz_right_outline_720.png" 285 ($y0 + 48) 1 $neonRed
        Draw-TintedNearest $pg "handheld_tablet_outline_720.png" 354 ($y0 + 40) 1 $t.Neut
        Draw-TintedNearest $pg "handheld_left_outline_720.png" 354 ($y0 + 40) 1 $neonBlue
        Draw-TintedNearest $pg "handheld_right_outline_720.png" 354 ($y0 + 40) 1 $neonRed

        # 1080p 1x row
        $pg.DrawString("1080p 1x:", $fontSm, $tbr, 480, ($y0 + 48))
        Draw-TintedNearest $pg "pro_outline_1080.png" 560 ($y0 + 32) 1 $t.Neut
        Draw-TintedNearest $pg "pair_left_outline_1080.png" 654 ($y0 + 32) 1 $neonBlue
        Draw-TintedNearest $pg "pair_right_outline_1080.png" 654 ($y0 + 32) 1 $neonRed
        Draw-TintedNearest $pg "horiz_left_outline_1080.png" 720 ($y0 + 44) 1 $neonBlue
        Draw-TintedNearest $pg "horiz_right_outline_1080.png" 812 ($y0 + 44) 1 $neonRed
        Draw-TintedNearest $pg "handheld_tablet_outline_1080.png" 904 ($y0 + 32) 1 $t.Neut
        Draw-TintedNearest $pg "handheld_left_outline_1080.png" 904 ($y0 + 32) 1 $neonBlue
        Draw-TintedNearest $pg "handheld_right_outline_1080.png" 904 ($y0 + 32) 1 $neonRed

        # 720p 4x nearest zoom row
        $zy = $y0 + 100
        $pg.DrawString("720p 4x zoom (true texels):", $fontSm, $tbr, 20, ($zy - 20))
        Draw-TintedNearest $pg "pro_outline_720.png" 20 $zy 4 $t.Neut
        Draw-TintedNearest $pg "pair_left_outline_720.png" 236 $zy 4 $neonBlue
        Draw-TintedNearest $pg "pair_right_outline_720.png" 236 $zy 4 $neonRed
        Draw-TintedNearest $pg "horiz_left_outline_720.png" 376 ($zy + 32) 4 $neonBlue
        Draw-TintedNearest $pg "horiz_right_outline_720.png" 586 ($zy + 32) 4 $neonRed
        Draw-TintedNearest $pg "handheld_tablet_outline_720.png" 796 $zy 4 $t.Neut
        Draw-TintedNearest $pg "handheld_left_outline_720.png" 796 $zy 4 $neonBlue
        Draw-TintedNearest $pg "handheld_right_outline_720.png" 796 $zy 4 $neonRed

        # 1080p 3x nearest zoom row (Pro + Handheld + Pair spot check)
        $zy2 = $y0 + 245
        Draw-TintedNearest $pg "pro_outline_1080.png" 1130 ($y0 + 100) 4 $t.Neut
        $pg.DrawString("1080p Pro 4x:", $fontSm, $tbr, 1130, ($y0 + 80))

        $br.Dispose(); $tbr.Dispose()
    }
    $font.Dispose(); $fontSm.Dispose()
    $pg.Dispose()
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $PreviewPath) | Out-Null
    $pbmp.Save($PreviewPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $pbmp.Dispose()
}

Write-Output "Generated 16 exact 1:1 8x-AA PNGs (8x 720p + 8x 1080p)."
Get-ChildItem $OutPngDir | Sort-Object Name | Select-Object Name, Length
