# SPDX-License-Identifier: GPL-3.0-or-later
# Pure vector Nintendo Switch controller indicator generator directly matching
# the approved hand-drawn silhouettes (Pro, Paired Vertical Joy-Con,
# Horizontal Left & Right Joy-Con, and Handheld Mode).
#
# Outputs:
#   - 16 pure-white tintable straight-RGBA PNG layers in data/resources/nx/controllers/
#   - Matching reference SVGs in extras/controller-vectors/ (outside RomFS)
#   - Preview contact sheet in $PreviewPath (if supplied)

param(
    [string]$PreviewPath = ""
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent $ScriptDir
$OutPngDir = Join-Path $RepoRoot "data\resources\nx\controllers"
$OutSvgDir = Join-Path $RepoRoot "extras\controller-vectors"

New-Item -ItemType Directory -Force -Path $OutPngDir | Out-Null
New-Item -ItemType Directory -Force -Path $OutSvgDir | Out-Null

# Remove legacy AI-generated PNGs if present
foreach ($old in @("ctrl_pro.png", "ctrl_joycon_pair.png", "ctrl_joycon_single.png", "ctrl_handheld.png")) {
    $p = Join-Path $OutPngDir $old
    if (Test-Path $p) { Remove-Item -Force $p }
}

$SS = 4 # 4x supersample for silky anti-aliased outlines at small sizes

function New-Canvas([int]$W, [int]$H) {
    $bmp = New-Object System.Drawing.Bitmap ($W * $SS), ($H * $SS), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.ScaleTransform([float]$SS, [float]$SS)
    return @{ Bmp = $bmp; G = $g; W = $W; H = $H }
}

function Save-LayerPng($Canvas, [string]$Name) {
    $Canvas.G.Dispose()
    $out = New-Object System.Drawing.Bitmap $Canvas.W, $Canvas.H, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($out)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($Canvas.Bmp, (New-Object System.Drawing.Rectangle 0, 0, $Canvas.W, $Canvas.H))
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

    $path = Join-Path $OutPngDir $Name
    $out.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $out.Dispose()
}

function New-WhitePen([float]$Width) {
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::White), $Width
    $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    return $pen
}

$WhiteBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::White)

function Build-ProPath {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    # Smooth symmetric Nintendo Switch Pro Controller contour (352 x 256)
    # Gently convex top edge -> rounded shoulders -> angled rounded grips -> concave bottom arch
    $p.StartFigure()
    $p.AddBezier(96, 26,  148, 22,  204, 22,  256, 26)      # Top bridge
    $p.AddBezier(256, 26, 286, 29,  298, 52,  307, 90)      # Right upper shoulder
    $p.AddBezier(307, 90, 322, 134, 336, 184, 330, 214)     # Right outer grip curve
    $p.AddBezier(330, 214, 325, 240, 292, 244, 274, 224)    # Right grip rounded tip
    $p.AddBezier(274, 224, 260, 206, 250, 186, 240, 174)    # Right inner grip curve
    $p.AddBezier(240, 174, 210, 170, 142, 170, 112, 174)    # Shallow bottom arch
    $p.AddBezier(112, 174, 102, 186, 92, 206, 78, 224)      # Left inner grip curve
    $p.AddBezier(78, 224, 60, 244, 27, 240, 22, 214)        # Left grip rounded tip
    $p.AddBezier(22, 214, 16, 184, 30, 134, 45, 90)         # Left outer grip curve
    $p.AddBezier(45, 90,  54, 52,   66, 29,   96, 26)       # Left upper shoulder
    $p.CloseFigure()
    return $p
}

function Build-VerticalJoyConPath([float]$X0, [float]$W, [float]$Y0, [float]$H, [bool]$IsLeft) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rt = 40.0
    $rb = 44.0
    $x1 = $X0 + $W
    $y1 = $Y0 + $H
    $p.StartFigure()
    if ($IsLeft) {
        # Flat straight inner rail on right (x1), generous rounded outer corners on left (x0)
        $p.AddLine($x1, $Y0, $X0 + $rt, $Y0)
        $p.AddArc($X0, $Y0, $rt * 2, $rt * 2, 270, -90)
        $p.AddLine($X0, $Y0 + $rt, $X0, $y1 - $rb)
        $p.AddArc($X0, $y1 - $rb * 2, $rb * 2, $rb * 2, 180, -90)
        $p.AddLine($X0 + $rb, $y1, $x1, $y1)
        $p.AddLine($x1, $y1, $x1, $Y0)
    } else {
        # Flat straight inner rail on left (x0), generous rounded outer corners on right (x1)
        $p.AddLine($X0, $Y0, $x1 - $rt, $Y0)
        $p.AddArc($x1 - $rt * 2, $Y0, $rt * 2, $rt * 2, 270, 90)
        $p.AddLine($x1, $Y0 + $rt, $x1, $y1 - $rb)
        $p.AddArc($x1 - $rb * 2, $y1 - $rb * 2, $rb * 2, $rb * 2, 0, 90)
        $p.AddLine($x1 - $rb, $y1, $X0, $y1)
        $p.AddLine($X0, $y1, $X0, $Y0)
    }
    $p.CloseFigure()
    return $p
}

function Build-HorizontalJoyConPath([float]$X0, [float]$W, [float]$Y0, [float]$H) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rb = 56.0
    $x1 = $X0 + $W
    $y1 = $Y0 + $H
    $p.StartFigure()
    # Flat straight top rail edge (90° top corners), generous curved bottom ends
    $p.AddLine($X0, $Y0, $x1, $Y0)
    $p.AddLine($x1, $Y0, $x1, $y1 - $rb)
    $p.AddArc($x1 - $rb * 2, $y1 - $rb * 2, $rb * 2, $rb * 2, 0, 90)
    $p.AddLine($x1 - $rb, $y1, $X0 + $rb, $y1)
    $p.AddArc($X0, $y1 - $rb * 2, $rb * 2, $rb * 2, 90, 90)
    $p.AddLine($X0, $y1 - $rb, $X0, $Y0)
    $p.CloseFigure()
    return $p
}

function Draw-DiamondButtons($G, $Pen, [float]$Cx, [float]$Cy, [float]$Dist, [float]$Radius) {
    $G.DrawEllipse($Pen, $Cx - $Radius, $Cy - $Dist - $Radius, $Radius * 2, $Radius * 2)
    $G.DrawEllipse($Pen, $Cx - $Radius, $Cy + $Dist - $Radius, $Radius * 2, $Radius * 2)
    $G.DrawEllipse($Pen, $Cx - $Dist - $Radius, $Cy - $Radius, $Radius * 2, $Radius * 2)
    $G.DrawEllipse($Pen, $Cx + $Dist - $Radius, $Cy - $Radius, $Radius * 2, $Radius * 2)
}

function Draw-DPadCross($G, $Pen, [float]$Cx, [float]$Cy, [float]$Arm, [float]$HalfT) {
    $pts = @(
        (New-Object System.Drawing.PointF ($Cx - $HalfT), ($Cy - $Arm)),
        (New-Object System.Drawing.PointF ($Cx + $HalfT), ($Cy - $Arm)),
        (New-Object System.Drawing.PointF ($Cx + $HalfT), ($Cy - $HalfT)),
        (New-Object System.Drawing.PointF ($Cx + $Arm),   ($Cy - $HalfT)),
        (New-Object System.Drawing.PointF ($Cx + $Arm),   ($Cy + $HalfT)),
        (New-Object System.Drawing.PointF ($Cx + $HalfT), ($Cy + $HalfT)),
        (New-Object System.Drawing.PointF ($Cx + $HalfT), ($Cy + $Arm)),
        (New-Object System.Drawing.PointF ($Cx - $HalfT), ($Cy + $Arm)),
        (New-Object System.Drawing.PointF ($Cx - $HalfT), ($Cy + $HalfT)),
        (New-Object System.Drawing.PointF ($Cx - $Arm),   ($Cy + $HalfT)),
        (New-Object System.Drawing.PointF ($Cx - $Arm),   ($Cy - $HalfT)),
        (New-Object System.Drawing.PointF ($Cx - $HalfT), ($Cy - $HalfT))
    )
    $G.DrawPolygon($Pen, $pts)
}

function Draw-PlusGlyph($G, $Pen, [float]$Cx, [float]$Cy, [float]$Arm) {
    $G.DrawLine($Pen, $Cx - $Arm, $Cy, $Cx + $Arm, $Cy)
    $G.DrawLine($Pen, $Cx, $Cy - $Arm, $Cx, $Cy + $Arm)
}

function Draw-LeftJoyConDetails($G, $PenMain, $PenMicro, [float]$X0, [float]$W, [float]$Y0, [float]$H) {
    # Shoulder arc L above top-left outer corner
    $G.DrawBezier($PenMicro, ($X0 + 8), ($Y0 - 1), ($X0 + 22), ($Y0 - 11), ($X0 + 52), ($Y0 - 13), ($X0 + 74), ($Y0 - 6))
    # Tiny '-' button top-inner
    $G.DrawLine($PenMicro, ($X0 + $W - 24), ($Y0 + 26), ($X0 + $W - 10), ($Y0 + 26))
    # Upper analog stick
    $sx = $X0 + $W * 0.48; $sy = $Y0 + 62; $sr = 18.0
    $G.DrawEllipse($PenMain, $sx - $sr, $sy - $sr, $sr * 2, $sr * 2)
    # Lower 4-button directional diamond
    Draw-DiamondButtons $G $PenMicro ($X0 + $W * 0.50) ($Y0 + 130) 20.0 7.6
    # Bottom Capture square
    $G.DrawRectangle($PenMicro, ($X0 + $W - 35), ($Y0 + 170), 13.0, 13.0)
}

function Draw-RightJoyConDetails($G, $PenMain, $PenMicro, [float]$X0, [float]$W, [float]$Y0, [float]$H) {
    # Shoulder arc R above top-right outer corner
    $x1 = $X0 + $W
    $G.DrawBezier($PenMicro, ($x1 - 8), ($Y0 - 1), ($x1 - 22), ($Y0 - 11), ($x1 - 52), ($Y0 - 13), ($x1 - 74), ($Y0 - 6))
    # Tiny '+' button top-inner
    Draw-PlusGlyph $G $PenMicro ($X0 + 18) ($Y0 + 26) 7.0
    # Upper 4-button ABXY diamond
    Draw-DiamondButtons $G $PenMicro ($X0 + $W * 0.50) ($Y0 + 64) 20.0 7.6
    # Lower analog stick
    $sx = $X0 + $W * 0.52; $sy = $Y0 + 130; $sr = 18.0
    $G.DrawEllipse($PenMain, $sx - $sr, $sy - $sr, $sr * 2, $sr * 2)
    # Bottom Home concentric circle
    $hx = $X0 + 26; $hy = $Y0 + 176
    $G.DrawEllipse($PenMicro, $hx - 9.0, $hy - 9.0, 18.0, 18.0)
    $G.FillEllipse($WhiteBrush, $hx - 4.2, $hy - 4.2, 8.4, 8.4)
}

# ==============================================================================
# 1. NINTENDO SWITCH PRO CONTROLLER (352 x 256)
# ==============================================================================
$proPath = Build-ProPath
$c = New-Canvas 352 256
$c.G.FillPath($WhiteBrush, $proPath)
Save-LayerPng $c "pro_body.png"

$c = New-Canvas 352 256
$pMain = New-WhitePen 10.5
$pDetail = New-WhitePen 8.5
$pMicro = New-WhitePen 7.0
# Twin curved L / R shoulder arcs above upper corners
$c.G.DrawBezier($pMain, 56, 40, 68, 12, 108, 10, 134, 24)
$c.G.DrawBezier($pMain, 296, 40, 284, 12, 244, 10, 218, 24)
# Signature diagonal grip seam lines
$c.G.DrawLine($pDetail, 46, 86, 112, 174)
$c.G.DrawLine($pDetail, 306, 86, 240, 174)
# Outer contour on top for seamless joins
$c.G.DrawPath($pMain, $proPath)
# Left analog stick (double circle)
$c.G.DrawEllipse($pDetail, 95 - 24, 86 - 24, 48, 48)
$c.G.DrawEllipse($pMicro,  95 - 14.5, 86 - 14.5, 29, 29)
# Lower-left classic D-pad cross
Draw-DPadCross $c.G $pDetail 126 144 21 7.8
# Center bridge micro buttons (- circle, Capture square, Home circle, + circle)
$c.G.DrawEllipse($pMicro, 136 - 6.0, 58 - 6.0, 12, 12)
$c.G.DrawRectangle($pMicro, 146, 78, 11, 11)
$c.G.DrawEllipse($pMicro, 194 - 6.0, 82 - 6.0, 12, 12)
$c.G.DrawEllipse($pMicro, 212 - 6.0, 58 - 6.0, 12, 12)
# Right analog stick (double circle)
$c.G.DrawEllipse($pDetail, 214 - 24, 144 - 24, 48, 48)
$c.G.DrawEllipse($pMicro,  214 - 14.5, 144 - 14.5, 29, 29)
# Top-right 4 ABXY button circles in diamond
Draw-DiamondButtons $c.G $pDetail 260 86 22.0 10.0
$pMain.Dispose(); $pDetail.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "pro_lines.png"
$proPath.Dispose()

# ==============================================================================
# 2. PAIRED VERTICAL JOY-CON (296 x 256)
# ==============================================================================
$jlPath = Build-VerticalJoyConPath 28 94 26 206 $true
$c = New-Canvas 296 256
$c.G.FillPath($WhiteBrush, $jlPath)
Save-LayerPng $c "pair_left_body.png"

$c = New-Canvas 296 256
$pMain = New-WhitePen 10.5; $pMicro = New-WhitePen 7.5
$c.G.DrawPath($pMain, $jlPath)
Draw-LeftJoyConDetails $c.G $pMain $pMicro 28 94 26 206
$pMain.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "pair_left_lines.png"
$jlPath.Dispose()

$jrPath = Build-VerticalJoyConPath 174 94 26 206 $false
$c = New-Canvas 296 256
$c.G.FillPath($WhiteBrush, $jrPath)
Save-LayerPng $c "pair_right_body.png"

$c = New-Canvas 296 256
$pMain = New-WhitePen 10.5; $pMicro = New-WhitePen 7.5
$c.G.DrawPath($pMain, $jrPath)
Draw-RightJoyConDetails $c.G $pMain $pMicro 174 94 26 206
$pMain.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "pair_right_lines.png"
$jrPath.Dispose()

# ==============================================================================
# 3. INDIVIDUAL HORIZONTAL JOY-CON — RIGHT & LEFT VARIANTS (384 x 144)
# ==============================================================================
$hPath = Build-HorizontalJoyConPath 18 348 16 108

# 3a. Horizontal RIGHT Joy-Con (exact match to user's middle-right drawing)
$c = New-Canvas 384 144
$c.G.FillPath($WhiteBrush, $hPath)
Save-LayerPng $c "horiz_right_body.png"

$c = New-Canvas 384 144
$pMain = New-WhitePen 9.5; $pMicro = New-WhitePen 7.0
# Curved R shoulder arc wrapping bottom-right outer edge
$c.G.DrawBezier($pMicro, 290, 128, 328, 130, 358, 108, 368, 72)
$c.G.DrawPath($pMain, $hPath)
# Home concentric circle (left-upper)
$c.G.DrawEllipse($pMicro, 108 - 11.5, 68 - 11.5, 23, 23)
$c.G.FillEllipse($WhiteBrush, 108 - 5.2, 68 - 5.2, 10.4, 10.4)
# Center-left analog stick
$c.G.DrawEllipse($pMain, 174 - 23, 68 - 23, 46, 46)
# Right 4 ABXY button diamond
Draw-DiamondButtons $c.G $pMicro 272 68 27.0 10.5
# Top-right tiny '+' cross
Draw-PlusGlyph $c.G $pMicro 332 38 9.0
$pMain.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "horiz_right_lines.png"

# 3b. Horizontal LEFT Joy-Con (physical Left Joy-Con rotated 90° CCW; rail on top)
$c = New-Canvas 384 144
$c.G.FillPath($WhiteBrush, $hPath)
Save-LayerPng $c "horiz_left_body.png"

$c = New-Canvas 384 144
$pMain = New-WhitePen 9.5; $pMicro = New-WhitePen 7.0
# Curved L shoulder arc wrapping bottom-left outer edge
$c.G.DrawBezier($pMicro, 94, 128, 56, 130, 26, 108, 16, 72)
$c.G.DrawPath($pMain, $hPath)
# Top-left tiny '-' bar
$c.G.DrawLine($pMicro, 46, 38, 66, 38)
# Left-center analog stick
$c.G.DrawEllipse($pMain, 114 - 23, 68 - 23, 46, 46)
# Right-center 4 directional button diamond
Draw-DiamondButtons $c.G $pMicro 216 68 27.0 10.5
# Right-upper Capture square
$c.G.DrawRectangle($pMicro, 276, 58, 19, 19)
$pMain.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "horiz_left_lines.png"
$hPath.Dispose()

# ==============================================================================
# 4. NINTENDO SWITCH HANDHELD MODE (576 x 256 — all 6 layers share canvas)
# ==============================================================================
# Tablet body (center)
$c = New-Canvas 576 256
$c.G.FillRectangle($WhiteBrush, 102, 26, 372, 206)
Save-LayerPng $c "handheld_tablet_body.png"

$c = New-Canvas 576 256
$pMain = New-WhitePen 10.5; $pBezel = New-WhitePen 8.0
# Subtle top-left power/volume bump on tablet top edge
$c.G.DrawLine($pBezel, 116, 20, 146, 20)
# Outer frame + inner rectangular screen bezel
$c.G.DrawRectangle($pMain, 102, 26, 372, 206)
$c.G.DrawRectangle($pBezel, 124, 46, 328, 166)
$pMain.Dispose(); $pBezel.Dispose()
Save-LayerPng $c "handheld_tablet_lines.png"

# Left attached Joy-Con (flush against tablet x=102)
$hlPath = Build-VerticalJoyConPath 14 88 26 206 $true
$c = New-Canvas 576 256
$c.G.FillPath($WhiteBrush, $hlPath)
Save-LayerPng $c "handheld_left_body.png"

$c = New-Canvas 576 256
$pMain = New-WhitePen 10.5; $pMicro = New-WhitePen 7.5
$c.G.DrawPath($pMain, $hlPath)
Draw-LeftJoyConDetails $c.G $pMain $pMicro 14 88 26 206
$pMain.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "handheld_left_lines.png"
$hlPath.Dispose()

# Right attached Joy-Con (flush against tablet x=474)
$hrPath = Build-VerticalJoyConPath 474 88 26 206 $false
$c = New-Canvas 576 256
$c.G.FillPath($WhiteBrush, $hrPath)
Save-LayerPng $c "handheld_right_body.png"

$c = New-Canvas 576 256
$pMain = New-WhitePen 10.5; $pMicro = New-WhitePen 7.5
$c.G.DrawPath($pMain, $hrPath)
Draw-RightJoyConDetails $c.G $pMain $pMicro 474 88 26 206
$pMain.Dispose(); $pMicro.Dispose()
Save-LayerPng $c "handheld_right_lines.png"
$hrPath.Dispose()

# ==============================================================================
# Reference SVGs in extras/controller-vectors/ (outside RomFS)
# ==============================================================================
$svgPro = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 352 256" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M56 40 C68 12 108 10 134 24 M296 40 C284 12 244 10 218 24" stroke-width="13"/>
  <path d="M96 26 C148 22 204 22 256 26 C286 29 298 52 307 90 C322 134 336 184 330 214 C325 240 292 244 274 224 C260 206 250 186 240 174 C210 170 142 170 112 174 C102 186 92 206 78 224 C60 244 27 240 22 214 C16 184 30 134 45 90 C54 52 66 29 96 26 Z" stroke-width="13"/>
  <line x1="46" y1="86" x2="112" y2="174" stroke-width="10.5"/>
  <line x1="306" y1="86" x2="240" y2="174" stroke-width="10.5"/>
  <circle cx="95" cy="86" r="24" stroke-width="10.5"/><circle cx="95" cy="86" r="14.5" stroke-width="8.5"/>
  <polygon points="118.2,123 133.8,123 133.8,136.2 147,136.2 147,151.8 133.8,151.8 133.8,165 118.2,165 118.2,151.8 105,151.8 105,136.2 118.2,136.2" stroke-width="10.5"/>
  <circle cx="136" cy="58" r="6" stroke-width="8.5"/><rect x="146" y="78" width="11" height="11" stroke-width="8.5"/>
  <circle cx="194" cy="82" r="6" stroke-width="8.5"/><circle cx="212" cy="58" r="6" stroke-width="8.5"/>
  <circle cx="214" cy="144" r="24" stroke-width="10.5"/><circle cx="214" cy="144" r="14.5" stroke-width="8.5"/>
  <circle cx="260" cy="64" r="10" stroke-width="10.5"/><circle cx="260" cy="108" r="10" stroke-width="10.5"/>
  <circle cx="238" cy="86" r="10" stroke-width="10.5"/><circle cx="282" cy="86" r="10" stroke-width="10.5"/>
</svg>
'@
$svgPair = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 296 256" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M122 26 H68 A40 40 0 0 0 28 66 V188 A44 44 0 0 0 72 232 H122 Z" stroke-width="12.5"/>
  <path d="M174 26 H228 A40 40 0 0 1 268 66 V188 A44 44 0 0 1 224 232 H174 Z" stroke-width="12.5"/>
  <path d="M36 25 C50 15 80 13 102 20 M260 25 C246 15 216 13 194 20" stroke-width="9"/>
  <line x1="98" y1="52" x2="112" y2="52" stroke-width="9"/>
  <circle cx="73" cy="88" r="18" stroke-width="12.5"/>
  <circle cx="75" cy="136" r="7.6" stroke-width="9"/><circle cx="75" cy="176" r="7.6" stroke-width="9"/><circle cx="55" cy="156" r="7.6" stroke-width="9"/><circle cx="95" cy="156" r="7.6" stroke-width="9"/>
  <rect x="87" y="196" width="13" height="13" stroke-width="9"/>
  <path d="M185 52 H199 M192 45 V59" stroke-width="9"/>
  <circle cx="221" cy="70" r="7.6" stroke-width="9"/><circle cx="221" cy="110" r="7.6" stroke-width="9"/><circle cx="201" cy="90" r="7.6" stroke-width="9"/><circle cx="241" cy="90" r="7.6" stroke-width="9"/>
  <circle cx="223" cy="156" r="18" stroke-width="12.5"/>
  <circle cx="200" cy="202" r="9" stroke-width="9"/><circle cx="200" cy="202" r="4.2" fill="currentColor" stroke="none"/>
</svg>
'@
$svgHorizR = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 384 144" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M290 128 C328 130 358 108 368 72" stroke-width="8.5"/>
  <path d="M18 16 H366 V68 A56 56 0 0 1 310 124 H74 A56 56 0 0 1 18 68 Z" stroke-width="11.5"/>
  <circle cx="108" cy="68" r="11.5" stroke-width="8.5"/><circle cx="108" cy="68" r="5.2" fill="currentColor" stroke="none"/>
  <circle cx="174" cy="68" r="23" stroke-width="11.5"/>
  <circle cx="272" cy="41" r="10.5" stroke-width="8.5"/><circle cx="272" cy="95" r="10.5" stroke-width="8.5"/><circle cx="245" cy="68" r="10.5" stroke-width="8.5"/><circle cx="299" cy="68" r="10.5" stroke-width="8.5"/>
  <path d="M323 38 H341 M332 29 V47" stroke-width="8.5"/>
</svg>
'@
$svgHorizL = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 384 144" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M94 128 C56 130 26 108 16 72" stroke-width="8.5"/>
  <path d="M18 16 H366 V68 A56 56 0 0 1 310 124 H74 A56 56 0 0 1 18 68 Z" stroke-width="11.5"/>
  <line x1="46" y1="38" x2="66" y2="38" stroke-width="8.5"/>
  <circle cx="114" cy="68" r="23" stroke-width="11.5"/>
  <circle cx="216" cy="41" r="10.5" stroke-width="8.5"/><circle cx="216" cy="95" r="10.5" stroke-width="8.5"/><circle cx="189" cy="68" r="10.5" stroke-width="8.5"/><circle cx="243" cy="68" r="10.5" stroke-width="8.5"/>
  <rect x="276" y="58" width="19" height="19" stroke-width="8.5"/>
</svg>
'@
$svgHandheld = @'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 576 256" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round">
  <path d="M102 26 H54 A40 40 0 0 0 14 66 V188 A44 44 0 0 0 58 232 H102 Z" stroke-width="12"/>
  <path d="M474 26 H522 A40 40 0 0 1 562 66 V188 A44 44 0 0 1 518 232 H474 Z" stroke-width="12"/>
  <rect x="102" y="26" width="372" height="206" stroke-width="12"/>
  <rect x="124" y="46" width="328" height="166" stroke-width="9.5"/>
  <line x1="116" y1="20" x2="146" y2="20" stroke-width="9.5"/>
</svg>
'@
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_pro.svg") $svgPro
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_pair.svg") $svgPair
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_horiz_right.svg") $svgHorizR
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_joycon_horiz_left.svg") $svgHorizL
Set-Content -Encoding UTF8 (Join-Path $OutSvgDir "switch_handheld.svg") $svgHandheld

$WhiteBrush.Dispose()

# ==============================================================================
# Optional visual preview contact sheet across all 3 theme backgrounds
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

    $pw = 1280; $ph = 760
    $pbmp = New-Object System.Drawing.Bitmap $pw, $ph
    $pg = [System.Drawing.Graphics]::FromImage($pbmp)
    $pg.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $pg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic

    $themes = @(
        @{ Name = "Dark OLED (#0B0F17)"; Bg = [System.Drawing.Color]::FromArgb(255, 11, 15, 23); Text = [System.Drawing.Color]::FromArgb(255, 235, 242, 255); ProBody = [System.Drawing.Color]::FromArgb(255, 72, 79, 92); ProLine = [System.Drawing.Color]::FromArgb(255, 224, 234, 248); TabBody = [System.Drawing.Color]::FromArgb(255, 24, 30, 42); TabLine = [System.Drawing.Color]::FromArgb(255, 220, 230, 245); WhtLine = [System.Drawing.Color]::FromArgb(255, 22, 27, 36); },
        @{ Name = "Light Grey (#D8DDE5)"; Bg = [System.Drawing.Color]::FromArgb(255, 216, 221, 229); Text = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); ProBody = [System.Drawing.Color]::FromArgb(255, 110, 118, 130); ProLine = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); TabBody = [System.Drawing.Color]::FromArgb(255, 78, 88, 104); TabLine = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); WhtLine = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); },
        @{ Name = "30th Anniversary (#C9CAC4)"; Bg = [System.Drawing.Color]::FromArgb(255, 201, 202, 196); Text = [System.Drawing.Color]::FromArgb(255, 30, 32, 36); ProBody = [System.Drawing.Color]::FromArgb(255, 110, 118, 130); ProLine = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); TabBody = [System.Drawing.Color]::FromArgb(255, 78, 88, 104); TabLine = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); WhtLine = [System.Drawing.Color]::FromArgb(255, 24, 34, 52); }
    )
    $neonBlue = [System.Drawing.Color]::FromArgb(255, 10, 185, 230)
    $neonRed  = [System.Drawing.Color]::FromArgb(255, 255, 60, 40)
    $oledWht  = [System.Drawing.Color]::FromArgb(255, 232, 232, 232)
    $darkLine = [System.Drawing.Color]::FromArgb(255, 22, 27, 36)
    $font = New-Object System.Drawing.Font "Segoe UI", 13, ([System.Drawing.FontStyle]::Bold)
    $fontSm = New-Object System.Drawing.Font "Segoe UI", 10

    for ($ti = 0; $ti -lt 3; $ti++) {
        $t = $themes[$ti]
        $y0 = $ti * 252
        $br = New-Object System.Drawing.SolidBrush $t.Bg
        $tbr = New-Object System.Drawing.SolidBrush $t.Text
        $pg.FillRectangle($br, 0, $y0, $pw, 252)
        $pg.DrawString("$($t.Name)  —  Top row: 4x zoom (108px tall) | Bottom row: 1x 720p actual (27px tall)", $font, $tbr, 24, ($y0 + 12))

        # 4x zoom row
        $zy = $y0 + 50
        Draw-TintedPng $pg "pro_body.png" 28 $zy 148 108 $t.ProBody
        Draw-TintedPng $pg "pro_lines.png" 28 $zy 148 108 $t.ProLine

        Draw-TintedPng $pg "pair_left_body.png" 220 $zy 124 108 $neonBlue
        Draw-TintedPng $pg "pair_left_lines.png" 220 $zy 124 108 $darkLine
        Draw-TintedPng $pg "pair_right_body.png" 220 $zy 124 108 $neonRed
        Draw-TintedPng $pg "pair_right_lines.png" 220 $zy 124 108 $darkLine

        Draw-TintedPng $pg "horiz_left_body.png" 390 ($zy + 21) 176 66 $neonBlue
        Draw-TintedPng $pg "horiz_left_lines.png" 390 ($zy + 21) 176 66 $darkLine

        Draw-TintedPng $pg "horiz_right_body.png" 600 ($zy + 21) 176 66 $neonRed
        Draw-TintedPng $pg "horiz_right_lines.png" 600 ($zy + 21) 176 66 $darkLine

        Draw-TintedPng $pg "handheld_tablet_body.png" 820 $zy 242 108 $t.TabBody
        Draw-TintedPng $pg "handheld_tablet_lines.png" 820 $zy 242 108 $t.TabLine
        Draw-TintedPng $pg "handheld_left_body.png" 820 $zy 242 108 $oledWht
        Draw-TintedPng $pg "handheld_left_lines.png" 820 $zy 242 108 $t.WhtLine
        Draw-TintedPng $pg "handheld_right_body.png" 820 $zy 242 108 $oledWht
        Draw-TintedPng $pg "handheld_right_lines.png" 820 $zy 242 108 $t.WhtLine

        # 1x 720p actual scale row (exact bottom-left footer simulation!)
        $ay = $y0 + 190
        $pg.DrawString("1x 720p:", $fontSm, $tbr, 24, ($ay + 4))
        Draw-TintedPng $pg "pro_body.png" 95 $ay 37 27 $t.ProBody
        Draw-TintedPng $pg "pro_lines.png" 95 $ay 37 27 $t.ProLine
        $pg.DrawString("1", $fontSm, $tbr, 138, ($ay + 5))

        Draw-TintedPng $pg "pair_left_body.png" 175 $ay 31 27 $neonBlue
        Draw-TintedPng $pg "pair_left_lines.png" 175 $ay 31 27 $darkLine
        Draw-TintedPng $pg "pair_right_body.png" 175 $ay 31 27 $neonRed
        Draw-TintedPng $pg "pair_right_lines.png" 175 $ay 31 27 $darkLine
        $pg.DrawString("2", $fontSm, $tbr, 212, ($ay + 5))

        Draw-TintedPng $pg "horiz_left_body.png" 250 ($ay + 5) 44 16.5 $neonBlue
        Draw-TintedPng $pg "horiz_left_lines.png" 250 ($ay + 5) 44 16.5 $darkLine
        $pg.DrawString("3", $fontSm, $tbr, 300, ($ay + 5))

        Draw-TintedPng $pg "horiz_right_body.png" 340 ($ay + 5) 44 16.5 $neonRed
        Draw-TintedPng $pg "horiz_right_lines.png" 340 ($ay + 5) 44 16.5 $darkLine
        $pg.DrawString("4", $fontSm, $tbr, 390, ($ay + 5))

        Draw-TintedPng $pg "handheld_tablet_body.png" 440 $ay 60.5 27 $t.TabBody
        Draw-TintedPng $pg "handheld_tablet_lines.png" 440 $ay 60.5 27 $t.TabLine
        Draw-TintedPng $pg "handheld_left_body.png" 440 $ay 60.5 27 $oledWht
        Draw-TintedPng $pg "handheld_left_lines.png" 440 $ay 60.5 27 $t.WhtLine
        Draw-TintedPng $pg "handheld_right_body.png" 440 $ay 60.5 27 $oledWht
        Draw-TintedPng $pg "handheld_right_lines.png" 440 $ay 60.5 27 $t.WhtLine
        $pg.DrawString("1", $fontSm, $tbr, 507, ($ay + 5))

        $br.Dispose(); $tbr.Dispose()
    }
    $font.Dispose(); $fontSm.Dispose()
    $pg.Dispose()
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $PreviewPath) | Out-Null
    $pbmp.Save($PreviewPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $pbmp.Dispose()
}

Write-Output "Generated 16 layered vector PNGs + 5 reference SVGs."
Get-ChildItem $OutPngDir | Select-Object Name, Length
